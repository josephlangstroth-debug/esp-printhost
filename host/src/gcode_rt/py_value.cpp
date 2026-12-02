// SPDX-License-Identifier: GPL-3.0-only
#include "ph/gcode_rt/py_value.h"

#include <set>
#include <typeinfo>
#include <unordered_map>
#include <vector>

namespace ph::gc {

namespace {

using jinja::value;
using jinja::value_kind;

bool is_seq(const value& v) { return v && (v->kind == value_kind::ARRAY || v->kind == value_kind::TUPLE); }

// the dicts the runtime itself builds and templates mutate; a subclass of the object type is a lazy view: a leaf
bool is_plain_dict(const value& v) {
    if (!v || v->kind != value_kind::OBJECT) return false;
    const jinja::value_t& ref = *v;
    return typeid(ref) == typeid(jinja::value_object_t);
}

bool is_container(const value& v) { return is_seq(v) || is_plain_dict(v); }

// Depth-first walk; `path` holds the containers on the way down.
struct Scan {
    std::set<const jinja::value_t*> done;
    std::vector<const jinja::value_t*> path;
    bool cycle = false;
    bool deep = false;

    void walk(const value& v) {
        if (!is_container(v) || cycle) return;
        const jinja::value_t* p = v.get();
        for (const jinja::value_t* q : path)
            if (q == p) {
                cycle = true;
                return;
            }
        if (done.count(p)) return;
        if (static_cast<int>(path.size()) >= kPyValueMaxDepth) {
            deep = true;
            return;
        }
        path.push_back(p);
        if (is_seq(v)) {
            for (const value& e : v->as_array()) walk(e);
        } else {
            for (const auto& kv : v->as_ordered_object()) {
                walk(kv.first);
                walk(kv.second);
            }
        }
        path.pop_back();
        done.insert(p);
    }
};

struct Repr {
    std::vector<const jinja::value_t*> path;

    std::string text(const value& v) {
        if (!is_container(v)) return kj_repr(v);
        const jinja::value_t* p = v.get();
        const bool seq = is_seq(v);
        const bool tuple = v->kind == value_kind::TUPLE;
        for (const jinja::value_t* q : path)
            if (q == p) return !seq ? "{...}" : tuple ? "(...)" : "[...]";
        if (static_cast<int>(path.size()) >= kPyValueMaxDepth) return "...";
        path.push_back(p);
        std::string out;
        if (seq) {
            const auto& items = v->as_array();
            out = tuple ? "(" : "[";
            for (size_t i = 0; i < items.size(); i++) out += (i ? ", " : "") + text(items[i]);
            if (tuple && items.size() == 1) out += ",";
            out += tuple ? ")" : "]";
        } else {
            out = "{";
            bool first = true;
            for (const auto& kv : v->as_ordered_object()) {
                out += (first ? "" : ", ") + text(kv.first) + ": " + text(kv.second);
                first = false;
            }
            out += "}";
        }
        path.pop_back();
        return out;
    }
};

struct Copy {
    std::unordered_map<const jinja::value_t*, value> memo;
    int depth = 0;

    value copy(const value& v) {
        if (!v) return v;
        if (!is_container(v)) return kj_deepcopy(v);  // scalars and lazy views are shared
        auto it = memo.find(v.get());
        if (it != memo.end()) return it->second;
        if (depth >= kPyValueMaxDepth)
            throw std::runtime_error("value is nested more than " + std::to_string(kPyValueMaxDepth) + " levels deep");
        depth++;
        value out;
        if (v->kind == value_kind::ARRAY) {
            // a list is in the memo before its items, so that an item that reaches it finds the copy
            auto arr = jinja::mk_val<jinja::value_array>();
            memo[v.get()] = arr;
            for (const value& e : v->as_array()) arr->val_arr.push_back(copy(e));
            out = arr;
        } else if (v->kind == value_kind::TUPLE) {
            // a tuple cannot reach itself except through a list or dict, which is in the memo already
            std::vector<value> items;
            items.reserve(v->as_array().size());
            for (const value& e : v->as_array()) items.push_back(copy(e));
            out = jinja::mk_val<jinja::value_tuple>(std::move(items));
            memo[v.get()] = out;
        } else {
            auto o = jinja::mk_val<jinja::value_object>();
            o->has_builtins = static_cast<const jinja::value_object_t&>(*v).has_builtins;
            memo[v.get()] = o;
            for (const auto& kv : v->as_ordered_object()) o->insert(copy(kv.first), copy(kv.second));
            out = o;
        }
        depth--;
        return out;
    }
};

void clear_all(const value& v, std::set<const jinja::value_t*>& seen) {
    if (!is_container(v) || !seen.insert(v.get()).second) return;
    // keep the children alive until the container is emptied, then let them go
    if (is_seq(v)) {
        std::vector<value> items = v->as_array();
        static_cast<jinja::value_array_t&>(*v).val_arr.clear();
        for (const value& e : items) clear_all(e, seen);
    } else {
        std::vector<std::pair<value, value>> items = v->as_ordered_object();
        auto& o = static_cast<jinja::value_object_t&>(*v);
        o.val_obj.clear();
        o.key_index.clear();
        for (const auto& kv : items) {
            clear_all(kv.first, seen);
            clear_all(kv.second, seen);
        }
    }
}

}  // namespace

std::string py_repr(const jinja::value& v) {
    if (!v) return "None";
    Scan s;
    s.walk(v);
    if (!s.cycle && !s.deep) {
        try {
            return kj_repr(v);
        } catch (const std::exception&) {
            // the engine refused for a reason of its own: fall through to the walk below
        }
    }
    Repr r;
    return r.text(v);
}

jinja::value py_deepcopy(const jinja::value& v) {
    Copy c;
    return c.copy(v);
}

void py_break_cycles(const jinja::value& v) {
    Scan s;
    s.walk(v);
    if (!s.cycle) return;
    std::set<const jinja::value_t*> seen;
    clear_all(v, seen);
}

}  // namespace ph::gc
