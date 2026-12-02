#include "runtime.h"
#include "unicode_min.h"
#include "value.h"
#include "pyfmt.h"
#include "pymethods.h"

#include <functional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <optional>
#include <algorithm>

#define FILENAME "jinja-value"

namespace jinja {

// func_args method implementations

value func_args::get_kwarg(const std::string & key, value default_val) const {
    for (const auto & arg : args) {
        if (is_val<value_kwarg>(arg)) {
            auto * kwarg = cast_val<value_kwarg>(arg);
            if (kwarg->key == key) {
                return kwarg->val;
            }
        }
    }
    return default_val;
}

value func_args::get_kwarg_or_pos(const std::string & key, size_t pos) const {
    value val = get_kwarg(key, mk_val<value_undefined>());

    if (val->is_undefined() && pos < count() && !is_val<value_kwarg>(args[pos])) {
        return args[pos];
    }

    return val;
}

value func_args::get_pos(size_t pos) const {
    if (count() > pos) {
        return args[pos];
    }
    throw raised_exception("Function '" + func_name + "' expected at least " + std::to_string(pos + 1) + " arguments, got " + std::to_string(count()));
}

value func_args::get_pos(size_t pos, value default_val) const {
    if (count() > pos) {
        return args[pos];
    }
    return default_val;
}

void func_args::push_back(const value & val) {
    args.push_back(val);
}

void func_args::push_front(const value & val) {
    args.insert(args.begin(), val);
}

const std::vector<value> & func_args::get_args() const {
    return args;
}

void func_args::ensure_kwargs(std::initializer_list<const char *> names) const {
    for (const auto & arg : args) {
        if (is_val<value_kwarg>(arg)) {
            auto * kwarg = cast_val<value_kwarg>(arg);
            if (std::find(names.begin(), names.end(), kwarg->key) == names.end()) {
                throw raised_exception("Function '" + func_name + "' got an unexpected keyword argument '" + kwarg->key + "'");
            }
        }
    }
}

std::vector<std::string> utf8_chars(const std::string & s) {
    std::vector<std::string> out;
    for (size_t i = 0; i < s.size();) {
        size_t j = i + 1;
        while (j < s.size() && (static_cast<unsigned char>(s[j]) & 0xC0) == 0x80) j++;
        out.push_back(s.substr(i, j - i));
        i = j;
    }
    return out;
}

/**
 * Function that mimics Python's array slicing.
 */
template<typename T>
static T slice(const T & array, int64_t start, int64_t stop, int64_t step = 1) {
    int64_t len = static_cast<int64_t>(array.size());
    int64_t direction = (step > 0) ? 1 : ((step < 0) ? -1 : 0);
    int64_t start_val = 0;
    int64_t stop_val = 0;
    if (direction >= 0) {
        start_val = start;
        if (start_val < 0) {
            start_val = std::max(len + start_val, (int64_t)0);
        } else {
            start_val = std::min(start_val, len);
        }

        stop_val = stop;
        if (stop_val < 0) {
            stop_val = std::max(len + stop_val, (int64_t)0);
        } else {
            stop_val = std::min(stop_val, len);
        }
    } else {
        start_val = start;
        if (start_val < 0) {
            start_val = std::max(len + start_val, (int64_t)0);
        } else {
            start_val = std::min(start_val, len - 1);
        }

        stop_val = stop;
        if (stop_val < -1) {
            stop_val = std::max(len + stop_val, (int64_t)-1);
        } else {
            stop_val = std::min(stop_val, len - 1);
        }
    }
    T result;
    if (direction == 0) {
        return result;
    }
    for (int64_t i = start_val; direction * i < direction * stop_val; i += step) {
        if (i >= 0 && i < len) {
            result.push_back(array[static_cast<size_t>(i)]);
        }
    }
    return result;
}

template<typename T>
static value empty_value_fn(const func_args &) {
    if constexpr (std::is_same_v<T, value_int>) {
        return mk_val<T>(0);
    } else if constexpr (std::is_same_v<T, value_float>) {
        return mk_val<T>(0.0);
    } else if constexpr (std::is_same_v<T, value_bool>) {
        return mk_val<T>(false);
    } else {
        return mk_val<T>();
    }
}

template<typename T>
static value empty_value_no_args_fn(const func_args & args) {
    args.ensure_kwargs();
    args.ensure_count(1, 1);
    return empty_value_fn<T>(args);
}

template<typename T>
static value test_type_fn(const func_args & args) {
    args.ensure_count(1);
    bool is_type = is_val<T>(args.get_pos(0));
    JJ_DEBUG("test_type_fn: type=%s result=%d", typeid(T).name(), is_type ? 1 : 0);
    return mk_val<value_bool>(is_type);
}
template<typename T, typename U>
static value test_type_fn(const func_args & args) {
    args.ensure_count(1);
    bool is_type = is_val<T>(args.get_pos(0)) || is_val<U>(args.get_pos(0));
    JJ_DEBUG("test_type_fn: type=%s or %s result=%d", typeid(T).name(), typeid(U).name(), is_type ? 1 : 0);
    return mk_val<value_bool>(is_type);
}
template<typename T, typename U, typename V>
static value test_type_fn(const func_args & args) {
    args.ensure_count(1);
    bool is_type = is_val<T>(args.get_pos(0)) || is_val<U>(args.get_pos(0)) || is_val<V>(args.get_pos(0));
    JJ_DEBUG("test_type_fn: type=%s, %s or %s result=%d", typeid(T).name(), typeid(U).name(), typeid(V).name(), is_type ? 1 : 0);
    return mk_val<value_bool>(is_type);
}
template<typename T, typename U, typename V, typename W>
static value test_type_fn(const func_args & args) {
    args.ensure_count(1);
    bool is_type = is_val<T>(args.get_pos(0)) || is_val<U>(args.get_pos(0)) || is_val<V>(args.get_pos(0)) || is_val<W>(args.get_pos(0));
    JJ_DEBUG("test_type_fn: type=%s, %s, %s or %s result=%d", typeid(T).name(), typeid(U).name(), typeid(V).name(), typeid(W).name(), is_type ? 1 : 0);
    return mk_val<value_bool>(is_type);
}
// Jinja2's eq, ne, lt, le, gt, ge tests are Python's operators: == and != by value, the orderings by py_compare
// (lists and tuples element by element, TypeError for a number and a str, ...)
// Jinja2's even (`value % 2 == 0`), odd (`value % 2 == 1`) and divisibleby (`value % num == 0`) tests (a float works, a str is a TypeError, a zero is ZeroDivisionError)
static bool mod_equals(const value & a, const value & b, double want) {
    auto num = [](const value & v) { return is_val<value_int>(v) || is_val<value_bool>(v) || is_val<value_float>(v); };
    if (is_val<value_string>(a)) {   // `value % num`: str % x is string formatting (a TypeError for a format that does not take x), and its text is never 0 or 1
        (void) py_percent_format(a->as_string().str(), b);
        return false;
    }
    if (a->is_undefined() || b->is_undefined()) throw std::runtime_error("UndefinedError: an undefined value used with %");   // Undefined.__mod__ and __rmod__ raise
    if (!num(a) || !num(b)) throw std::runtime_error("TypeError: unsupported operand type(s) for %: '" + py_type_name(a) + "' and '" + py_type_name(b) + "'");
    return py_num_mod(a, b)->as_float() == want;
}

// a >= b: Python's operator, so false when either is nan (not "not a < b"); anything but two numbers orders by py_compare
static bool test_ge(const value & a, const value & b) {
    auto num = [](const value & v) { return is_val<value_int>(v) || is_val<value_bool>(v) || is_val<value_float>(v); };
    if (num(a) && num(b)) { const int c = py_num_cmp(a, b); return c == 0 || c == 1; }
    return !(py_compare(a, b) < 0);
}

template<value_compare_op op>
static value test_compare_fn(const func_args & args) {
    args.ensure_count(2, 2);
    const value & a = args.get_pos(0);
    const value & b = args.get_pos(1);
    bool r;
    switch (op) {
        case value_compare_op::eq: r = py_equal(a, b); break;
        case value_compare_op::ne: r = !py_equal(a, b); break;
        case value_compare_op::lt: r = py_compare(a, b) < 0; break;
        case value_compare_op::gt: r = py_compare(b, a) < 0; break;
        default: r = test_ge(a, b); break;   // ge
    }
    return mk_val<value_bool>(r);
}

static void append_codepoint_as_ascii_json_escape(std::string & out, uint32_t codepoint) {
    auto append_u16 = [&out](uint32_t value) {
        char buf[8];
        snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(value));
        out += buf;
    };

    if (codepoint <= 0xFFFF) {
        append_u16(codepoint);
        return;
    }

    codepoint -= 0x10000;
    append_u16(0xD800 + ((codepoint >> 10) & 0x3FF));
    append_u16(0xDC00 + (codepoint & 0x3FF));
}

static std::string json_ensure_ascii_preserving_format(const std::string & json_str) {
    std::string output;
    output.reserve(json_str.size());

    bool in_string = false;
    bool escaped = false;

    for (size_t pos = 0; pos < json_str.size();) {
        const char ch = json_str[pos];
        if (!in_string) {
            output.push_back(ch);
            if (ch == '"') {
                in_string = true;
            }
            ++pos;
            continue;
        }

        if (escaped) {
            output.push_back(ch);
            escaped = false;
            ++pos;
            continue;
        }

        if (ch == '\\') {
            output.push_back(ch);
            escaped = true;
            ++pos;
            continue;
        }

        if (ch == '"') {
            output.push_back(ch);
            in_string = false;
            ++pos;
            continue;
        }

        const unsigned char uch = static_cast<unsigned char>(ch);
        if (uch < 0x80) {
            output.push_back(ch);
            ++pos;
            continue;
        }

        auto parsed = common_parse_utf8_codepoint(json_str, pos);
        if (parsed.status != utf8_parse_result::SUCCESS) {
            output += "\\ufffd";
            ++pos;
            continue;
        }

        append_codepoint_as_ascii_json_escape(output, parsed.codepoint);
        pos += parsed.bytes_consumed;
    }

    return output;
}


static value tojson(const func_args & args) {
    args.ensure_count(1, 5);
    value val_ascii      = args.get_kwarg_or_pos("ensure_ascii", 1);
    value val_indent     = args.get_kwarg_or_pos("indent",       2);
    value val_separators = args.get_kwarg_or_pos("separators",   3);
    value val_sort       = args.get_kwarg_or_pos("sort_keys",    4);
    int indent = -1;
    if (args.ctx.is_get_stats) {
        // mark as used (recursively) for stats
        auto val_input = args.get_pos(0);
        value_t::stats_t::mark_used(val_input, true);
    }
    if (is_val<value_int>(val_indent)) {
        indent = static_cast<int>(val_indent->as_int());
    }
    const bool sort_keys = val_sort->as_bool(); // undefined == false
    const bool ensure_ascii = val_ascii->as_bool(); // undefined == false
    auto separators = (is_val<value_array>(val_separators) ? val_separators : mk_val<value_array>())->as_array();
    std::string item_sep = separators.size() > 0 ? separators[0]->as_string().str() : (indent < 0 ? ", " : ",");
    std::string key_sep = separators.size() > 1 ? separators[1]->as_string().str() : ": ";
    std::string json_str = value_to_json(args.get_pos(0), indent, item_sep, key_sep, sort_keys);
    if (ensure_ascii) {
        json_str = json_ensure_ascii_preserving_format(json_str);
    }
    return mk_val<value_string>(json_str);
}

// Jinja2's own test signatures (the table is generated from them): the arguments of a test call, `args` = the value followed by the
// arguments as written (keywords included), are bound the way Python binds a call: a keyword by its parameter name, a surplus,
// missing, unknown or doubly given argument is a TypeError (the operator tests, eq lt ..., are operator functions that take no keyword).
// The result has positional arguments only.
func_args bind_test_args(const std::string & test_name, const func_args & args) {
    struct sig { const char * name; size_t nargs; const char * kws; };
    static const sig sigs[] = {
#include "test_sigs.inc"
    };
    func_args out(args.ctx);
    out.func_name = args.func_name;
    const auto & all = args.get_args();
    for (const sig & sg : sigs) {
        if (test_name != sg.name) continue;
        std::vector<value> pos;
        std::vector<std::pair<std::string, value>> kw;
        for (size_t i = 1; i < all.size(); i++) {
            if (const auto * k = cast_val<value_kwarg>(all[i])) kw.emplace_back(k->key, k->val);
            else pos.push_back(all[i]);
        }
        if (pos.size() > sg.nargs) throw std::runtime_error("TypeError: test '" + test_name + "' takes " + std::to_string(sg.nargs) + " argument(s) besides the value, " + std::to_string(pos.size()) + " given");
        if (!kw.empty() && sg.nargs > 0 && std::string(sg.kws).empty()) throw std::runtime_error("TypeError: test '" + test_name + "' takes no keyword arguments");
        std::vector<std::string> names;
        { std::istringstream ns(sg.kws); std::string w; while (ns >> w) names.push_back(w); }
        std::vector<value> bound = pos;
        bound.resize(sg.nargs);
        for (const auto & kv : kw) {
            const size_t idx = static_cast<size_t>(std::find(names.begin(), names.end(), kv.first) - names.begin());
            if (idx >= names.size()) throw std::runtime_error("TypeError: test '" + test_name + "' got an unexpected keyword argument '" + kv.first + "'");
            if (bound[idx]) throw std::runtime_error("TypeError: test '" + test_name + "' got multiple values for argument '" + kv.first + "'");
            bound[idx] = kv.second;
        }
        for (size_t i = 0; i < bound.size(); i++) {
            if (!bound[i]) throw std::runtime_error("TypeError: test '" + test_name + "' takes " + std::to_string(sg.nargs) + " argument(s) besides the value, " + std::to_string(pos.size() + kw.size()) + " given");
        }
        out.push_back(all[0]);
        for (const auto & v : bound) out.push_back(v);
        return out;
    }
    for (const auto & a : all) out.push_back(a);
    return out;
}

template<bool is_reject, bool lookup_attr>
static value select_or_reject(const func_args & args) {
    // example: array | select("odd") -> test_is_odd(item)
    // example: array | selectattr("status", "equalto", "active") -> test_is_equalto(item.status, "active")
    // Jinja2's prepare_select_or_reject: the positional arguments are (seq, [attr], [test name, test arguments...]) and the keywords
    // go to the test; without a test name the keywords are not used at all and the item's truth is tested. The name is looked up when an
    // item is tested (an empty sequence never looks at it), so a bad name, a bad argument list or a wrong test signature is no error then.
    constexpr size_t test_pos = lookup_attr ? 2 : 1;
    std::vector<value> pos;
    std::vector<value> kws;
    for (const auto & a : args.get_args()) {
        if (is_val<value_kwarg>(a)) kws.push_back(a); else pos.push_back(a);
    }
    if (pos.empty()) throw std::runtime_error("TypeError: " + args.func_name + " needs a sequence");
    if (lookup_attr && pos.size() < 2) throw std::runtime_error("FilterArgumentError: Missing parameter for attribute name");
    args.ensure_val<value_array>(pos[0]);
    value attr;
    if constexpr (lookup_attr) {
        attr = pos[1];   // a name, an int index or none (the item itself): make_attrgetter takes any of them
    }

    const auto arr = pos[0]->as_array();
    auto out = mk_val<value_array>();
    if (arr.empty()) return out;
    auto & builtins = global_builtins();
    auto test_it = builtins.end();
    std::string test_name;
    if (pos.size() > test_pos) {
        const value & nm = pos[test_pos];
        if (is_val<value_string>(nm)) {
            test_name = nm->as_string().str();
            test_it = kj_test_known(test_name) ? builtins.find("test_is_" + test_name) : builtins.end();   // only Jinja2 2.11's own tests (no Jinja 3 `test`)
        }
        if (test_it == builtins.end()) throw std::runtime_error("TemplateRuntimeError: no test named " + (is_val<value_string>(nm) ? "'" + test_name + "'" : value_to_string_repr(nm)));
    }

    value val_default = mk_val<value_undefined>();
    for (const auto & item : arr) {
        value val = item;
        if constexpr (lookup_attr) {
            val = py_attr_value(item, attr, val_default);
        }
        bool is_selected;
        if (test_it == builtins.end()) {
            is_selected = val->as_bool();
        } else {
            func_args test_args(args.ctx);
            test_args.push_back(val);
            for (size_t i = test_pos + 1; i < pos.size(); i++) test_args.push_back(pos[i]);
            for (const auto & k : kws) test_args.push_back(k);
            is_selected = test_it->second(bind_test_args(test_name, test_args))->as_bool();
        }
        if constexpr (is_reject) is_selected = !is_selected;
        if (is_selected) out->push_back(item);
    }
    return out;
}

// Jinja2's do_default(value, default_value='', boolean=False): only an Undefined is replaced, None is a value;
// with boolean=True anything falsy is replaced too
static value default_value(const func_args & args) {
    args.ensure_kwargs({"default_value", "boolean"});
    args.ensure_count(1, 3);
    value input = args.get_pos(0);
    value dflt = args.get_kwarg("default_value", nullptr);
    if (!dflt && args.count() > 1 && !is_val<value_kwarg>(args.get_args()[1])) {
        dflt = args.get_args()[1];
    }
    if (!dflt) {
        dflt = mk_val<value_string>("");
    }
    bool check_bool = args.get_kwarg_or_pos("boolean", 2)->as_bool(); // undefined == false
    const bool no_value = input->is_undefined() || (check_bool && !input->as_bool());
    return no_value ? dflt : input;
}

static value toobject(const func_args & args) {
    auto out = mk_val<value_object>();
    value iter = args.get_pos(0, mk_val<value_undefined>());
    bool iter_first = false;
    if (is_val<value_array>(iter) || is_val<value_string>(iter)) {
        // dict(iterable): every item is an iterable of exactly two items (a 2-tuple or list, a 2-character str, a dict of two keys, a range(2)...)
        iter_first = true;
        const std::vector<value> items = is_val<value_string>(iter) ? py_iterate(iter) : array_seq(iter) == value_array_t::SEQ_GENERATOR ? py_take_all(iter)->as_array() : iter->as_array();
        for (size_t n = 0; n < items.size(); n++) {
            const value & it = items[n];
            std::vector<value> pair;
            if (is_val<value_array>(it)) pair = array_seq(it) == value_array_t::SEQ_GENERATOR ? py_take_all(it)->as_array() : it->as_array();
            else if (is_val<value_string>(it) || is_val<value_object>(it)) pair = py_iterate(it);
            else throw raised_exception("TypeError: cannot convert dictionary update sequence element #" + std::to_string(n) + " to a sequence");
            if (pair.size() != 2) throw raised_exception("ValueError: dictionary update sequence element #" + std::to_string(n) + " has length " + std::to_string(pair.size()) + "; 2 is required");
            out->insert(pair[0], pair[1]);
        }
    } else if (is_val<value_object>(iter)) {
        iter_first = true;
        for (const auto & pair : iter->as_ordered_object()) {
            JJ_DEBUG("namespace/dict: adding key '%s'", pair.first->as_string().str().c_str());
            out->insert(pair.first, pair.second);
        }
    }
    for (const auto & arg : args.get_args()) {
        if (is_val<value_kwarg>(arg)) {
            auto kwarg = cast_val<value_kwarg>(arg);
            JJ_DEBUG("namespace/dict: adding key '%s'", kwarg->key.c_str());
            out->insert(kwarg->key, kwarg->val);
        } else if (!iter_first) {
            throw raised_exception("namespace/dict() arguments must be kwargs, dict and/or iterable of tuples, not " + arg->type());
        }
        iter_first = false;
    }
    return out;
}

const func_builtins & global_builtins() {
    static const func_builtins builtins = {
        {"raise_exception", [](const func_args & args) -> value {
            args.ensure_vals<value_string>();
            std::string msg = args.get_pos(0)->as_string().str();
            throw raised_exception("Jinja Exception: " + msg);
        }},
        {"dict", toobject},
        {"namespace", [](const func_args & args) -> value {
            // unlike a dict, a namespace has no methods: ns.items is the attribute, as in jinja2
            value out = toobject(args);
            cast_val<value_object>(out)->has_builtins = false;
            cast_val<value_object>(out)->is_namespace = true;
            return out;
        }},
        {"joiner", [](const func_args & args) -> value {
            // jinja2.utils.Joiner(sep=', '): the first call gives '', every later one the separator
            value sep = mk_val<value_string>(", ");
            size_t npos = 0;
            for (const auto & a : args.get_args()) {
                if (const auto * k = cast_val<value_kwarg>(a)) {
                    if (k->key != "sep") throw std::runtime_error("TypeError: __init__() got an unexpected keyword argument '" + k->key + "'");
                    sep = k->val;
                } else if (++npos > 1) throw std::runtime_error("TypeError: __init__() takes from 1 to 2 positional arguments but more were given");
                else sep = a;
            }
            auto used = std::make_shared<bool>(false);
            return mk_val<value_func>("joiner", [sep, used](const func_args & a) -> value {
                if (a.count() != 0) throw std::runtime_error("TypeError: __call__() takes 1 positional argument but more were given");
                if (!*used) { *used = true; return mk_val<value_string>(""); }
                return sep;
            });
        }},
        {"strftime_now", [](const func_args & args) -> value {
            args.ensure_vals<value_string>();
            std::string format = args.get_pos(0)->as_string().str();
            // get current time
            // TODO: make sure this is the same behavior as Python's strftime
            char buf[100];
            if (std::strftime(buf, sizeof(buf), format.c_str(), std::localtime(&args.ctx.current_time))) {
                return mk_val<value_string>(std::string(buf));
            } else {
                throw raised_exception("strftime_now: failed to format time");
            }
        }},
        {"range", [](const func_args & args) -> value {
            args.ensure_count(1, 3);
            // a bool is an int in Python (range(true) is [0]); anything else is a TypeError
            for (size_t i = 0; i < args.count(); i++) {
                const value & a = args.get_pos(i);
                if (!is_val<value_int>(a) && !is_val<value_bool>(a)) throw std::runtime_error("TypeError: '" + py_type_name(a) + "' object cannot be interpreted as an integer");
            }

            auto arg0 = args.get_pos(0);
            auto arg1 = args.get_pos(1, mk_val<value_undefined>());
            auto arg2 = args.get_pos(2, mk_val<value_undefined>());

            int64_t start, stop, step;
            if (args.count() == 1) {
                start = 0;
                stop = arg0->as_int();
                step = 1;
            } else if (args.count() == 2) {
                start = arg0->as_int();
                stop = arg1->as_int();
                step = 1;
            } else {
                start = arg0->as_int();
                stop = arg1->as_int();
                step = arg2->as_int();
            }

            auto out = mk_val<value_array>();
            if (step == 0) {
                throw raised_exception("range() step argument must not be zero");
            }
            out->seq = value_array_t::SEQ_RANGE;
            out->aux[0] = start; out->aux[1] = stop; out->aux[2] = step;
            if (out->range_len() > 100000) {   // range(2**40)|length must not build a trillion items: they are made when something needs them
                out->lazy = true;
                return out;
            }
            if (step > 0) {
                for (int64_t i = start; i < stop; i += step) {
                    out->push_back(mk_val<value_int>(i));
                }
            } else {
                for (int64_t i = start; i > stop; i += step) {
                    out->push_back(mk_val<value_int>(i));
                }
            }
            return out;
        }},
        {"tojson", tojson},

        // tests
        {"test_is_boolean", test_type_fn<value_bool>},
        {"test_is_callable", [](const func_args & args) -> value {   // an Undefined is callable until it is called, and so is the loop object (LoopContext.__call__)
            const value & v = args.get_pos(0);
            return mk_val<value_bool>(is_val<value_func>(v) || is_val<value_undefined>(v) || (is_val<value_object>(v) && cast_val<value_object>(v)->is_loop));
        }},
        {"test_is_odd", [](const func_args & args) -> value {
            return mk_val<value_bool>(mod_equals(args.get_pos(0), mk_val<value_int>(2), 1.0));
        }},
        {"test_is_even", [](const func_args & args) -> value {
            return mk_val<value_bool>(mod_equals(args.get_pos(0), mk_val<value_int>(2), 0.0));
        }},
        {"test_is_false", [](const func_args & args) -> value {
            args.ensure_count(1);
            bool val = is_val<value_bool>(args.get_pos(0)) && !args.get_pos(0)->as_bool();
            return mk_val<value_bool>(val);
        }},
        {"test_is_true", [](const func_args & args) -> value {
            args.ensure_count(1);
            bool val = is_val<value_bool>(args.get_pos(0)) && args.get_pos(0)->as_bool();
            return mk_val<value_bool>(val);
        }},
        {"test_is_divisibleby", [](const func_args & args) -> value {
            args.ensure_count(2, 2);
            return mk_val<value_bool>(mod_equals(args.get_pos(0), args.get_pos(1), 0.0));
        }},
        {"test_is_string", test_type_fn<value_string>},
        {"test_is_integer", test_type_fn<value_int>},
        {"test_is_float", test_type_fn<value_float>},
        {"test_is_number", test_type_fn<value_int, value_float, value_bool>},
        {"test_is_iterable", [](const func_args & args) -> value {
            const value & v = args.get_pos(0);
            if (is_val<value_object>(v) && cast_val<value_object>(v)->is_namespace) return mk_val<value_bool>(false);
            return mk_val<value_bool>(is_val<value_object>(v) || is_val<value_array>(v) || is_val<value_string>(v) || is_val<value_undefined>(v));
        }},
        {"test_is_sequence", [](const func_args & args) -> value {
            // len(value) and value.__getitem__: a generator and a dict view fail one of them
            const value & v = args.get_pos(0);
            if (is_val<value_object>(v) && (cast_val<value_object>(v)->is_namespace || cast_val<value_object>(v)->is_status || cast_val<value_object>(v)->is_loop)) return mk_val<value_bool>(false);
            const auto sq = array_seq(v);
            if (sq == value_array_t::SEQ_GENERATOR || sq == value_array_t::SEQ_DICT_VIEW) return mk_val<value_bool>(false);
            if (sq == value_array_t::SEQ_RANGE && static_cast<const value_array_t *>(v.get())->range_len128() > INT64_MAX) return mk_val<value_bool>(false);   // len() raises OverflowError
            return mk_val<value_bool>(is_val<value_object>(v) || is_val<value_array>(v) || is_val<value_string>(v) || is_val<value_undefined>(v));
        }},
        {"test_is_mapping", [](const func_args & args) -> value {
            const value & v = args.get_pos(0);
            return mk_val<value_bool>(is_val<value_object>(v) && !cast_val<value_object>(v)->is_namespace && !cast_val<value_object>(v)->is_status && !cast_val<value_object>(v)->is_loop);
        }},
        {"test_is_lower", [](const func_args & args) -> value {
            args.ensure_count(1, 1);   // Jinja2: str(value).islower()
            func_args none_args(args.ctx);
            return py_get_attr(mk_val<value_string>(value_to_py_str(args.get_pos(0))), "islower")->invoke(none_args);
        }},
        {"test_is_upper", [](const func_args & args) -> value {
            args.ensure_count(1, 1);   // Jinja2: str(value).isupper()
            func_args none_args(args.ctx);
            return py_get_attr(mk_val<value_string>(value_to_py_str(args.get_pos(0))), "isupper")->invoke(none_args);
        }},
        {"test_is_none", test_type_fn<value_none>},
        {"test_is_defined", [](const func_args & args) -> value {
            args.ensure_count(1);
            bool res = !args.get_pos(0)->is_undefined();
            JJ_DEBUG("test_is_defined: result=%d", res ? 1 : 0);
            return mk_val<value_bool>(res);
        }},
        {"test_is_undefined", test_type_fn<value_undefined>},
        {"test_is_eq", test_compare_fn<value_compare_op::eq>},
        {"test_is_==", test_compare_fn<value_compare_op::eq>},
        {"test_is_!=", test_compare_fn<value_compare_op::ne>},
        {"test_is_<", test_compare_fn<value_compare_op::lt>},
        {"test_is_>", test_compare_fn<value_compare_op::gt>},
        {"test_is_>=", test_compare_fn<value_compare_op::ge>},
        {"test_is_<=", [](const func_args & args) -> value {
            args.ensure_count(2, 2);
            return mk_val<value_bool>(test_ge(args.get_pos(1), args.get_pos(0)));
        }},
        {"test_is_equalto", test_compare_fn<value_compare_op::eq>},
        {"test_is_ge", test_compare_fn<value_compare_op::ge>},
        {"test_is_le", [](const func_args & args) -> value {
            args.ensure_count(2, 2);
            return mk_val<value_bool>(test_ge(args.get_pos(1), args.get_pos(0)));
        }},
        {"test_is_gt", test_compare_fn<value_compare_op::gt>},
        {"test_is_greaterthan", test_compare_fn<value_compare_op::gt>},
        {"test_is_lt", test_compare_fn<value_compare_op::lt>},
        {"test_is_lessthan", test_compare_fn<value_compare_op::lt>},
        {"test_is_ne", test_compare_fn<value_compare_op::ne>},
        {"test_is_in", [](const func_args & args) -> value {
            args.ensure_count(2);
            auto needle   = args.get_pos(0);
            auto haystack = args.get_pos(1);
            if (is_val<value_undefined>(haystack)) {
                return mk_val<value_bool>(false);
            }
            if (is_val<value_array>(haystack)) {
                if (array_seq(haystack) == value_array_t::SEQ_DICT_VIEW && cast_val<value_array>(haystack)->aux[0] == 0 &&
                    (is_val<value_array>(needle) && !is_val<value_tuple>(needle))) {   // a keys() view tests with hash(): a list or dict is unhashable
                    throw raised_exception("TypeError: unhashable type: '" + needle->type() + "'");
                }
                for (const auto & item : haystack->as_array()) {
                    if (py_equal_elem(needle, item)) {
                        return mk_val<value_bool>(true);
                    }
                }
                return mk_val<value_bool>(false);
            }
            if (is_val<value_string>(haystack)) {
                if (!is_val<value_string>(needle)) {
                    throw raised_exception("TypeError: 'in' test expects args[1] as string when args[0] is string, got args[1] as " + needle->type());
                }
                return mk_val<value_bool>(
                    haystack->as_string().str().find(needle->as_string().str()) != std::string::npos);
            }
            if (is_val<value_object>(haystack)) {
                return mk_val<value_bool>(haystack->has_key(needle));
            }
            throw raised_exception("'in' test expects iterable as first argument, got " + haystack->type());
        }},
        {"test_is_test", [](const func_args & args) -> value {
            args.ensure_vals<value_string>();
            auto & builtins = global_builtins();
            std::string test_name = cast_val<value_string>(args.get_pos(0))->val_str.str();
            auto it = builtins.find("test_is_" + test_name);
            bool res = it != builtins.end();
            return mk_val<value_bool>(res);
        }},
        {"test_is_sameas", [](const func_args & args) -> value {
            // Check if an object points to the same memory address as another object
            args.ensure_count(2);
            auto a = args.get_pos(0);
            auto b = args.get_pos(1);
            bool res = false;
            if (!is_val<value_undefined>(a) && !is_val<value_undefined>(b)) {
                if (is_val<value_none>(a) && is_val<value_none>(b)) {
                    res = true;
                } else if (is_val<value_bool>(a) && is_val<value_bool>(b)) {
                    if (a->as_bool() == b->as_bool()) {
                        res = true;
                    }
                } else if (is_val<value_int>(a) && is_val<value_int>(b)) {
                    const int64_t x = a->as_int();
                    // Allow comparison within small-int cache range
                    if (x >= -5 && x <= 256 && x == b->as_int()) {
                        res = true;
                    }
                } else if (a == b) {
                    res = true;
                }
            }
            return mk_val<value_bool>(res);
        }},
        {"test_is_escaped", [](const func_args & args) -> value {
            // hasattr(value, '__html__'): only a Markup has it, and kjinja has no Markup type, so a str cannot be told (|e, |safe
            // and |tojson results are Markup in Jinja2); every other kind of value is certainly not escaped
            args.ensure_count(1, 1);
            if (is_val<value_string>(args.get_pos(0))) throw not_implemented_exception("escaped test of a str: kjinja has no Markup type");
            return mk_val<value_bool>(false);
        }},
        {"test_is_filter", [](const func_args & args) -> value {
            (void)args;
            throw not_implemented_exception("filter test not implemented");
        }},
    };
    return builtins;
}

value find_builtin_func(context & ctx, const std::string & name, value & input) {
    JJ_DEBUG("Trying built-in function '%s' for type %s", name.c_str(), input->type().c_str());
    if (ctx.is_get_stats) {
        value_t::stats_t::mark_used(input);
        input->stats.ops.insert(name);
    }
    const auto & builtins = input->get_builtins();
    auto it = builtins.find(name);
    if (it != builtins.end()) {
        JJ_DEBUG("Binding built-in '%s'", name.c_str());
        return mk_val<value_func>(name, it->second, input);
    }
    return nullptr;
}

value try_builtin_func(context & ctx, const std::string & name, value & input, bool undef_on_missing) {
    value func = find_builtin_func(ctx, name, input);
    if (func) {
        return func;
    }
    if (undef_on_missing) {
        return mk_val<value_undefined>(name);
    }
    throw std::runtime_error("TypeError: the filter '" + name + "' does not apply to type " + input->type() + " (Unknown (built-in) filter)");
}

static value apply_filter_impl(context & ctx, std::string filter_id, value input, const func_args & args);

__int128 value_array_t::range_len128() const {
    const __int128 a = aux[0], b = aux[1], s = aux[2];
    if (s > 0) return b > a ? (b - a - 1) / s + 1 : 0;
    return a > b ? (a - b - 1) / -s + 1 : 0;
}

int64_t value_array_t::range_len() const {
    const __int128 n = range_len128();
    return n > INT64_MAX ? INT64_MAX : static_cast<int64_t>(n);
}

void value_array_t::sync_impl() const {
    auto * self = const_cast<value_array_t *>(this);
    if (pending) {
        auto work = std::move(pending);   // a generator that raised is finished: asked again it is empty
        pending = nullptr;
        work(*self);
        return;
    }
    if (seq == SEQ_DICT_VIEW && src) {   // keys(), values(), items() follow the dict as it is now
        std::vector<value> out;
        for (const auto & kv : src->as_ordered_object()) {
            out.push_back(aux[0] == 0 ? kv.first : aux[0] == 1 ? kv.second : value(mk_val<value_tuple>(kv)));
        }
        self->val_arr = std::move(out);
        return;
    }
    if (lazy) {
        const int64_t n = range_len();
        if (n > 20000000) throw std::runtime_error("MemoryError: a range of " + std::to_string(n) + " items is too long to build");
        std::vector<value> out;
        out.reserve(static_cast<size_t>(n));
        for (int64_t i = 0; i < n; i++) out.push_back(mk_val<value_int>(aux[0] + i * aux[2]));
        self->val_arr = std::move(out);
        self->lazy = false;
    }
}

value py_take_all(const value & v) {
    auto out = mk_val<value_array>(v->as_array());
    if (array_seq(v) == value_array_t::SEQ_GENERATOR) static_cast<value_array_t *>(v.get())->val_arr.clear();
    return out;
}

// Jinja2 2.11's |select, |reject, |selectattr, |rejectattr, |map, |batch, |slice, |unique return generators and |reverse an iterator
// (|dictsort, |sort, |groupby, |list, |sort return lists). A generator is true, has no length, cannot be indexed, and gives its items once.
// Python rejects a surplus positional argument and an unknown keyword (TypeError); the table is generated from Jinja2's own signatures
static void check_filter_signature(const std::string & filter_id, const func_args & args) {
    struct sig { const char * name; int maxpos; const char * kws; bool variadic; };
    static const sig sigs[] = {
#include "filter_sigs.inc"
    };
    for (const sig & sg : sigs) {
        if (filter_id != sg.name) continue;
        if (sg.variadic) {
            // do_format(value, *args, **kwargs): the first parameter can be given a second time by name
            if (filter_id == "format") for (const auto & a : args.get_args()) if (const auto * k = cast_val<value_kwarg>(a)) if (k->key == "value") throw std::runtime_error("TypeError: do_format() got multiple values for argument 'value'");
            return;
        }
        int pos = 0;
        for (const auto & a : args.get_args()) if (!is_val<value_kwarg>(a)) pos++;
        std::vector<std::string> names;
        { std::istringstream ns(sg.kws); std::string w; while (ns >> w) names.push_back(w); }
        for (const auto & a : args.get_args()) {
            if (const auto * k = cast_val<value_kwarg>(a)) {
                const auto at = std::find(names.begin(), names.end(), k->key);
                if (at == names.end()) throw std::runtime_error("TypeError: filter '" + filter_id + "' got an unexpected keyword argument '" + k->key + "'");
                if (at - names.begin() < pos) throw std::runtime_error("TypeError: filter '" + filter_id + "' got multiple values for argument '" + k->key + "'");
            }
        }
        if (pos > sg.maxpos) throw std::runtime_error("TypeError: filter '" + filter_id + "' takes at most " + std::to_string(sg.maxpos) + " argument(s) besides the value, " + std::to_string(pos) + " were given");
        return;
    }
}

// Jinja2 2.11's own filter and test names (the parser rejects any other, as Jinja2 does when it compiles a template)
bool kj_filter_known(const std::string & name) {
    struct sig { const char * name; int maxpos; const char * kws; bool variadic; };
    static const sig sigs[] = {
#include "filter_sigs.inc"
    };
    for (const sig & sg : sigs) if (name == sg.name) return true;
    return false;
}

bool kj_test_known(const std::string & name) {
    struct sig { const char * name; size_t nargs; const char * kws; };
    static const sig sigs[] = {
#include "test_sigs.inc"
    };
    for (const sig & sg : sigs) if (name == sg.name) return true;
    return false;
}

static value apply_filter_now(context & ctx, std::string filter_id, value input, const func_args & args);

// |select, |reject, |selectattr, |rejectattr, |map, |batch, |slice and |unique are generator functions in Jinja2 2.11: nothing of them
// runs (not the check of the input, not the lookup of the test or filter, not the reading of the list) until the result is consumed,
// and then it reads the container as it is at that moment. |reverse of a list is a list_reverseiterator that starts at the index
// the last item had when it was made.
static bool kj_lazy_filter(const std::string & id) {
    return id == "select" || id == "reject" || id == "selectattr" || id == "rejectattr" || id == "map" || id == "batch" || id == "slice" || id == "unique";
}

value apply_filter_by_name(context & ctx, std::string filter_id, value input, const func_args & args) {
    check_filter_signature(filter_id, args);
    const bool plain_list_reverse = filter_id == "reverse" && is_val<value_array>(input) && !is_val<value_tuple>(input) && array_seq(input) == value_array_t::SEQ_LIST;
    if (kj_lazy_filter(filter_id) || plain_list_reverse) {
        auto g = mk_val<value_array>();
        g->seq = value_array_t::SEQ_GENERATOR;
        g->aux[0] = filter_id == "map" ? 1 : filter_id == "batch" ? 2 : filter_id == "slice" ? 3 : filter_id == "unique" ? 4 : filter_id == "reverse" ? 5 : 0;
        if (plain_list_reverse) {
            const int64_t start = static_cast<int64_t>(input->as_array().size()) - 1;
            g->pending = [input, start](value_array_t & self) {
                const auto & arr = input->as_array();
                if (start >= static_cast<int64_t>(arr.size())) return;   // the list shrank: the iterator is past its end
                for (int64_t i = start; i >= 0; --i) self.val_arr.push_back(arr[static_cast<size_t>(i)]);
            };
            return g;
        }
        // the filter runs in a scope of its own: the one it was written in may be gone when the generator is consumed
        auto tctx = std::make_shared<context>(std::string());
        tctx->current_time = ctx.current_time;
        tctx->is_get_stats = ctx.is_get_stats;
        auto targs = std::make_shared<func_args>(*tctx);
        targs->func_name = args.func_name;
        for (const auto & a : args.get_args()) targs->push_back(a);
        g->pending = [tctx, targs, filter_id, input](value_array_t & self) {
            value r = apply_filter_now(*tctx, filter_id, input, *targs);
            self.val_arr = r->as_array();
        };
        return g;
    }
    return apply_filter_now(ctx, filter_id, input, args);
}

static value apply_filter_now(context & ctx, std::string filter_id, value input, const func_args & args) {
    if (filter_id == "map") {
        // do_map's prepare_map runs whatever the input is (even an Undefined or an empty list): with no positional argument only an
        // `attribute` keyword (and `default`) makes an attribute lookup, any other keyword is an error, and nothing at all is an error
        size_t npos = 0;
        bool has_attribute = false;
        std::string extra;
        for (const auto & x : args.get_args()) {
            if (const auto * k = cast_val<value_kwarg>(x)) {
                if (k->key == "attribute") has_attribute = true;
                else if (k->key != "default" && extra.empty()) extra = k->key;
            } else npos++;
        }
        if (npos == 0 && !has_attribute) throw std::runtime_error("FilterArgumentError: map requires a filter argument");
        if (npos == 0 && !extra.empty()) throw std::runtime_error("FilterArgumentError: Unexpected keyword argument '" + extra + "'");
    }
    if (filter_id == "selectattr" || filter_id == "rejectattr") {
        // prepare_select_or_reject runs whatever the input is (an Undefined, a None, a number): the attribute name is a positional argument
        size_t npos = 0;
        for (const auto & x : args.get_args()) if (!is_val<value_kwarg>(x)) npos++;
        if (npos == 0) throw std::runtime_error("FilterArgumentError: Missing parameter for attribute name");
    }
    if (filter_id == "items") throw std::runtime_error("TemplateAssertionError: no filter named 'items'");   // Jinja 3.x only
    if (is_val<value_object>(input) && cast_val<value_object>(input)->is_status) {   // Klipper's GetStatusWrapper: iterable and subscriptable, nothing else
        if (filter_id == "length" || filter_id == "count") throw std::runtime_error("TypeError: object of type 'GetStatusWrapper' has no len()");
        if (filter_id == "last" || filter_id == "reverse") throw std::runtime_error("TypeError: 'GetStatusWrapper' object is not reversible");
        if (filter_id == "tojson") throw std::runtime_error("TypeError: Object of type GetStatusWrapper is not JSON serializable");
        if (filter_id == "dictsort") throw std::runtime_error("AttributeError: 'GetStatusWrapper' object has no attribute 'items'");
    }
    if (is_val<value_object>(input) && cast_val<value_object>(input)->is_loop) {   // the LoopContext has a length and cannot be reversed; iterating it is refused in py_iterate
        value none;
        if (filter_id == "length" || filter_id == "count") return input->at(std::string("length"), none);
        if (filter_id == "last" || filter_id == "reverse" || filter_id == "dictsort") throw std::runtime_error(filter_id == "dictsort" ? "AttributeError: 'LoopContext' object has no attribute 'items'" : "TypeError: 'LoopContext' object is not reversible");
    }
    if (is_val<value_object>(input) && cast_val<value_object>(input)->is_namespace && filter_id == "dictsort") throw std::runtime_error("AttributeError: items");
    if (filter_id == "string") return mk_val<value_string>(value_to_py_str(input));   // soft_unicode(value): str() of anything, Undefined is ''
    const auto seq = array_seq(input);
    // the input was a list, tuple, range, dict view or dict: reversed() of it is an iterator (of a generator it is a list)
    const bool from_seq = seq != value_array_t::SEQ_GENERATOR && (is_val<value_array>(input) || is_val<value_object>(input));
    if (seq == value_array_t::SEQ_RANGE) {   // length, first and last of a range are arithmetic (range(2**40) has no items to build)
        const auto * r = static_cast<const value_array_t *>(input.get());
        const int64_t n = r->range_len();
        if (filter_id == "length" || filter_id == "count") {
            if (r->range_len128() > INT64_MAX) throw std::runtime_error("OverflowError: Python int too large to convert to C ssize_t");   // len() of that range
            return mk_val<value_int>(n);
        }
        if (filter_id == "first") return n > 0 ? value(mk_val<value_int>(r->aux[0])) : value(mk_val<value_undefined>("No first item, sequence was empty."));
        if (filter_id == "last") return n > 0 ? value(mk_val<value_int>(static_cast<int64_t>(r->aux[0] + (r->range_len128() - 1) * r->aux[2]))) : value(mk_val<value_undefined>("No last item, sequence was empty."));
    }
    // which Python generator or iterator a result stands for (only its printed text depends on it)
    int64_t gen_code = filter_id == "map" ? 1 : filter_id == "batch" ? 2 : filter_id == "slice" ? 3 : filter_id == "unique" ? 4 : 0;
    if ((is_val<value_int>(input) || is_val<value_bool>(input) || is_val<value_float>(input)) &&
        (filter_id == "map" || filter_id == "select" || filter_id == "reject" || filter_id == "selectattr" || filter_id == "rejectattr")) {
        // Jinja2 runs `if seq: for item in seq`: a falsy number is an empty sequence, a truthy one is not iterable
        if (input->as_bool()) throw std::runtime_error("TypeError: '" + py_type_name(input) + "' object is not iterable");
        auto g = mk_val<value_array>();
        g->seq = value_array_t::SEQ_GENERATOR;
        g->aux[0] = filter_id == "map" ? 1 : 0;
        return g;
    }
    if (filter_id == "reverse") {
        if (input->is_undefined()) gen_code = 6;   // reversed(Undefined) works (it has __len__ and __getitem__): a `reversed` object of no items
        else if (is_val<value_object>(input)) gen_code = 8;
        else if (seq == value_array_t::SEQ_DICT_VIEW) gen_code = 8 + static_cast<const value_array_t *>(input.get())->aux[0];
        else if (seq == value_array_t::SEQ_RANGE) gen_code = 7;
        else gen_code = is_val<value_tuple>(input) ? 6 : 5;
    }
    if (seq != value_array_t::SEQ_LIST && is_val<value_array>(input) &&
        (filter_id == "upper" || filter_id == "lower" || filter_id == "capitalize" || filter_id == "title" || filter_id == "e" || filter_id == "escape" ||
         filter_id == "forceescape" || filter_id == "center" || filter_id == "wordcount" || filter_id == "replace" || filter_id == "trim" ||
         filter_id == "striptags" || filter_id == "truncate" || filter_id == "pprint" || filter_id == "format" || filter_id == "safe")) {
        // these filters work on str(value) (or print repr(value), pprint) and so see `range(0, 3)`, `dict_keys(['b'])`, `<generator object ..>`, not a list
        const std::string text = value_to_py_str(input);
        if (filter_id == "pprint") return mk_val<value_string>(text);
        if (filter_id == "truncate") {
            // do_truncate returns the object itself when len(s) <= length (a generator has no len; a longer range or view cannot be sliced and joined)
            if (seq == value_array_t::SEQ_GENERATOR) throw std::runtime_error("TypeError: object of type '" + py_type_name(input) + "' has no len()");
            // do_truncate(env, s, length=255, killwords=False, end='...', leeway=None): asserts length >= len(end) and leeway >= 0 first,
            // then `len(s) <= length + leeway` (the policy's leeway is 5)
            value tp[4];
            { size_t k = 0; for (const auto & a : args.get_args()) if (!is_val<value_kwarg>(a) && k < 4) tp[k++] = a; }
            for (const auto & a : args.get_args()) if (const auto * kw = cast_val<value_kwarg>(a)) {
                const size_t i = kw->key == "length" ? 0 : kw->key == "killwords" ? 1 : kw->key == "end" ? 2 : 3;
                tp[i] = kw->val;
            }
            auto num = [](const value & v, double dflt) -> double {
                if (!v) return dflt;
                if (is_val<value_int>(v) || is_val<value_bool>(v)) return static_cast<double>(v->as_int());
                if (is_val<value_float>(v)) return v->as_float();
                if (v->is_none()) return dflt;
                throw std::runtime_error("TypeError: '>=' not supported between instances of '" + py_type_name(v) + "' and 'int'");
            };
            const double length = num(tp[0], 255);
            const double leeway = tp[3] && tp[3]->is_none() ? 5 : num(tp[3], 5);
            const double end_len = tp[2] ? (is_val<value_string>(tp[2]) ? static_cast<double>(utf8_chars(tp[2]->as_string().str()).size()) : throw std::runtime_error("TypeError: object has no len()")) : 3;
            if (!(length >= end_len)) throw std::runtime_error("AssertionError: expected length >= " + std::to_string(static_cast<int64_t>(end_len)) + ", got " + value_to_string_repr(tp[0] ? tp[0] : mk_val<value_int>(255)));
            if (!(leeway >= 0)) throw std::runtime_error("AssertionError: expected leeway >= 0");
            const int64_t n = seq == value_array_t::SEQ_RANGE ? static_cast<const value_array_t *>(input.get())->range_len() : static_cast<int64_t>(input->as_array().size());
            if (!(static_cast<double>(n) <= length + leeway))
                throw std::runtime_error("TypeError: " + std::string(seq == value_array_t::SEQ_RANGE ? "can only concatenate" : "'" + py_type_name(input) + "' object is not subscriptable"));
            return mk_val<value_string>(text);
        }
        input = mk_val<value_string>(text);
    } else if (seq == value_array_t::SEQ_GENERATOR) {
        if (filter_id == "length" || filter_id == "count") throw std::runtime_error("TypeError: object of type 'generator' has no len()");
        if (filter_id == "last") throw std::runtime_error("TypeError: 'generator' object is not reversible");
        if (filter_id == "first") {   // next(iter(g)): takes one item
            auto * g = cast_val<value_array>(input);
            g->as_array();   // runs a pending generator
            if (g->val_arr.empty()) return mk_val<value_undefined>("No first item, sequence was empty.");
            value f = g->val_arr.front();
            g->val_arr.erase(g->val_arr.begin());
            return f;
        }
        static const char * const iterating[] = {"list", "join", "sum", "min", "max", "sort", "unique", "map", "select", "reject", "selectattr",
                                                 "rejectattr", "batch", "slice", "groupby", "reverse", "dictsort"};
        for (const char * n : iterating) {
            if (filter_id == n) { input = py_take_all(input); break; }
        }
    } else if (seq != value_array_t::SEQ_LIST && filter_id != "default" && filter_id != "d" && filter_id != "attr" && filter_id != "tojson") {   // |attr looks at the object itself (range.stop, __class__)
        if (seq == value_array_t::SEQ_DICT_VIEW && filter_id == "random") throw std::runtime_error("TypeError: 'dict_keys' object is not subscriptable");
        input = mk_val<value_array>(input->as_array());   // a view or a range filters like a list (|default hands the same object back)
    }
    value out = apply_filter_impl(ctx, filter_id, input, args);
    if (is_val<value_array>(out) && array_seq(out) == value_array_t::SEQ_LIST) {
        const bool gen = filter_id == "select" || filter_id == "reject" || filter_id == "selectattr" || filter_id == "rejectattr" ||
                         filter_id == "map" || filter_id == "batch" || filter_id == "slice" || filter_id == "unique" ||
                         (filter_id == "reverse" && (from_seq || input->is_undefined()));
        if (gen) {
            if (is_val<value_tuple>(out)) out = mk_val<value_array>(out->as_array());   // reversed(tuple) is an iterator too, not a tuple
            static_cast<value_array_t *>(out.get())->seq = value_array_t::SEQ_GENERATOR;
            static_cast<value_array_t *>(out.get())->aux[0] = gen_code;
        }
    }
    return out;
}

static value apply_filter_impl(context & ctx, std::string filter_id, value input, const func_args & args) {
    if (filter_id == "format") {
        // Jinja2's do_format filter is `str(value) % (kwargs or args)`; the `.format()` string METHOD is a different thing
        std::vector<value> pos;
        auto kw = mk_val<value_object>();
        for (const auto & a : args.get_args()) {
            if (auto * k = cast_val<value_kwarg>(a)) {
                kw->insert(k->key, k->val);
            } else {
                pos.push_back(a);
            }
        }
        if (!pos.empty() && !kw->val_obj.empty()) {
            throw raised_exception("can't handle positional and keyword arguments at the same time");
        }
        value rhs = kw->val_obj.empty() ? value(mk_val<value_tuple>(std::move(pos))) : value(kw);
        return mk_val<value_string>(py_percent_format(value_to_py_str(input), rhs));
    }
    if (filter_id == "count") {
        filter_id = "length";
    } else if (filter_id == "d") {
        filter_id = "default";
    } else if (filter_id == "e" || filter_id == "forceescape") {
        filter_id = "escape";
    } else if (filter_id == "trim") {
        filter_id = "strip";
    }

    // these three do not depend on the type of the value in Jinja2 (and an Undefined or a None must reach them)
    if (filter_id == "int") {
        return py_filter_int(input, args);
    } else if (filter_id == "float") {
        return py_filter_float(input, args);
    } else if (filter_id == "round") {
        return py_filter_round(input, args);
    } else if (filter_id == "tojson") {
        // Jinja2's do_tojson: json.dumps(value, sort_keys=True, indent=indent) (ensure_ascii on), then < > & ' written as \u003c ...
        value indent = mk_val<value_none>();
        size_t npos = 0;
        for (const auto & a : args.get_args()) {
            if (auto * k = cast_val<value_kwarg>(a)) { if (k->key == "indent") indent = k->val; else throw raised_exception("Function 'tojson' got an unexpected keyword argument '" + k->key + "'"); }
            else { if (++npos > 1) throw std::runtime_error("TypeError: do_tojson() takes from 2 to 3 positional arguments but more were given"); indent = a; }
        }
        {
            // json.dumps raises TypeError for an Undefined (or a function) anywhere inside the value
            std::function<void(const value &, int)> check = [&](const value & x, int depth) {
                if (x->is_undefined() || is_val<value_func>(x) || (is_val<value_object>(x) && (cast_val<value_object>(x)->is_namespace || cast_val<value_object>(x)->is_status || cast_val<value_object>(x)->is_loop)) ||
                    (is_val<value_array>(x) && array_seq(x) != value_array_t::SEQ_LIST)) {   // a range, a dict view, a generator or an iterator is no list to json.dumps
                    throw std::runtime_error("TypeError: Object of type " + py_type_name(x) + " is not JSON serializable");
                }
                if (depth > 200) return;
                if (is_val<value_array>(x)) for (const auto & e : x->as_array()) check(e, depth + 1);
                else if (is_val<value_object>(x)) for (const auto & kv : x->as_ordered_object()) check(kv.second, depth + 1);
            };
            check(input, 0);
        }
        // json.dumps(indent=..): None is compact; an int or bool is that many spaces (' ' * indent: a negative one is none, but newlines
        // still come); a str is used as it is; anything else fails when the encoder builds ' ' * indent (a str value never gets that far)
        std::string unit;
        bool indented = true;
        if (indent->is_none()) indented = false;
        else if (is_val<value_int>(indent) || is_val<value_bool>(indent)) {
            const int64_t n = indent->as_int();   // json.dumps builds ' ' * indent first: a huge one is a MemoryError there (a clamp would print the wrong text)
            // (JSONEncoder.encode answers a str before it looks at the indent, so a str value never builds ' ' * indent)
            if (n > (1 << 20) && !is_val<value_string>(input)) throw std::runtime_error("MemoryError: the tojson indent is too large (kjinja stops at 1 MiB)");
            if (n > 0 && !is_val<value_string>(input)) unit.assign(static_cast<size_t>(n), ' ');
        }
        else if (is_val<value_string>(indent)) unit = indent->as_string().str();
        else if (!is_val<value_string>(input)) {
            if (indent->is_undefined()) throw std::runtime_error("UndefinedError: " + indent->type() + " is undefined");
            throw std::runtime_error("TypeError: can't multiply sequence by non-int of type '" + py_type_name(indent) + "'");
        } else indented = false;
        std::string json = value_to_json_unit(input, indented ? &unit : nullptr, indented ? "," : ", ", ": ", true), res;
        json = json_ensure_ascii_preserving_format(json);
        for (char c : json) {
            switch (c) {
                case '<': res += "\\u003c"; break; case '>': res += "\\u003e"; break;
                case '&': res += "\\u0026"; break; case '\'': res += "\\u0027"; break; default: res += c;
            }
        }
        return mk_val<value_string>(res);
    } else if (filter_id == "center" || filter_id == "truncate" || filter_id == "wordcount" || filter_id == "striptags" || filter_id == "filesizeformat" ||
               filter_id == "safe" || filter_id == "upper" || filter_id == "lower" || filter_id == "capitalize" || filter_id == "escape" || filter_id == "urlencode" || filter_id == "batch" ||
               filter_id == "slice" || filter_id == "groupby" || filter_id == "attr" || filter_id == "dictsort" || filter_id == "indent" || filter_id == "random") {
        value out;
        if (py_apply_filter(filter_id, input, args, out)) return out;
        throw std::runtime_error("internal: py_apply_filter does not know " + filter_id);
    } else if (filter_id == "replace") {
        // Jinja2's do_replace(eval_ctx, s, old, new, count=None): str(value).replace(str(old), str(new), count), count=None meaning all;
        // the parameters can be given by name (check_filter_signature has refused a name given twice)
        value p[3];
        size_t npos = 0;
        for (const auto & a : args.get_args()) if (!is_val<value_kwarg>(a) && npos < 3) p[npos++] = a;
        for (const auto & a : args.get_args()) {
            if (auto * k = cast_val<value_kwarg>(a)) {
                const size_t i = k->key == "old" ? 0 : k->key == "new" ? 1 : 2;
                p[i] = k->val;
            }
        }
        if (!p[0] || !p[1]) throw std::runtime_error("TypeError: do_replace() missing required argument: '" + std::string(p[0] ? "new" : "old") + "'");
        func_args margs(ctx);
        margs.push_back(mk_val<value_string>(value_to_py_str(p[0])));
        margs.push_back(mk_val<value_string>(value_to_py_str(p[1])));
        if (p[2] && !p[2]->is_none()) margs.push_back(p[2]);   // an Undefined count is the TypeError of str.replace
        return py_get_attr(mk_val<value_string>(value_to_py_str(input)), "replace")->invoke(margs);
    } else if (filter_id == "abs") {
        return py_filter_abs(input);
    } else if (filter_id == "title") {
        return py_filter_title(input);
    } else if (filter_id == "join") {
        return py_filter_join(input, args);
    } else if (filter_id == "sort") {
        return py_filter_sort(input, args);
    } else if (filter_id == "min" || filter_id == "max") {
        return py_filter_minmax(input, args, filter_id == "max");
    } else if (filter_id == "unique") {
        return py_filter_unique(input, args);
    } else if (filter_id == "sum") {
        return py_filter_sum(input, args);
    } else if (filter_id == "pprint") {
        return mk_val<value_string>(py_pformat(input));   // pprint.pformat, a long dict is wrapped over lines at 80 columns
    }

    // a str iterates over its characters and a dict over its keys in Python: the list filters accept both
    if ((is_val<value_string>(input) || is_val<value_object>(input)) && (
        filter_id == "list" || filter_id == "first" || filter_id == "last" || filter_id == "map" || filter_id == "select" ||
        filter_id == "reject" || filter_id == "selectattr" || filter_id == "rejectattr" || filter_id == "sum" ||
        filter_id == "batch" || filter_id == "slice" || filter_id == "groupby")) {
        input = mk_val<value_array>(py_iterate(input));
    }
    if (filter_id == "reverse" && !is_val<value_array>(input)) {
        // Jinja2's do_reverse: a str is reversed to a str, anything else iterable to a list
        if (is_val<value_string>(input)) {
            std::vector<std::string> chars = utf8_chars(input->as_string().str());
            std::string out;
            for (auto it = chars.rbegin(); it != chars.rend(); ++it) out += *it;
            return mk_val<value_string>(out);
        }
        if (is_val<value_object>(input) || input->is_undefined()) {
            std::vector<value> items = py_iterate(input);
            std::reverse(items.begin(), items.end());
            return mk_val<value_array>(std::move(items));
        }
        throw std::runtime_error("FilterArgumentError: argument must be iterable");
    }

    if (filter_id == "default" && (is_val<value_object>(input) || is_val<value_func>(input))) {
        // the filter does not depend on the type of the value (a dict has no builtin methods of its own here)
        func_args dargs(ctx);
        dargs.push_back(input);
        for (const auto & a : args.get_args()) dargs.push_back(a);
        return default_value(dargs);
    }
    if (filter_id == "strip") {
        // Jinja2's do_trim: soft_unicode(value).strip(chars), the str.strip of Python (whole Unicode whitespace set, chars must be a str or none)
        // (`chars` may be given by name: do_trim(value, chars=None))
        func_args sargs(ctx);
        for (const auto & x : args.get_args()) {
            if (const auto * k = cast_val<value_kwarg>(x)) sargs.push_back(k->val); else sargs.push_back(x);
        }
        return py_get_attr(mk_val<value_string>(value_to_py_str(input)), "strip")->invoke(sargs);
    }

    // TODO: Refactor filters so this coercion can be done automatically
    if (!input->is_undefined() && !is_val<value_string>(input) && (
        filter_id == "capitalize" ||
        filter_id == "lower" ||
        filter_id == "replace" ||
        filter_id == "strip" ||
        filter_id == "title" ||
        filter_id == "upper" ||
        filter_id == "wordcount"
    )) {
        JJ_DEBUG("Coercing %s to String for '%s' filter", input->type().c_str(), filter_id.c_str());
        input = mk_val<value_string>(input->as_string());
    }

    return try_builtin_func(ctx, filter_id, input)->invoke(args);
}


const func_builtins & value_int_t::get_builtins() const {
    static const func_builtins builtins = {
        {"default", default_value},
        {"abs", [](const func_args & args) -> value {
            args.ensure_vals<value_int>();
            int64_t val = args.get_pos(0)->as_int();
            return mk_val<value_int>(val < 0 ? -val : val);
        }},
        {"int", [](const func_args & args) -> value {
            args.ensure_vals<value_int>();
            return mk_val<value_int>(args.get_pos(0)->as_int());
        }},
        {"float", [](const func_args & args) -> value {
            args.ensure_vals<value_int>();
            double val = static_cast<double>(args.get_pos(0)->as_int());
            return mk_val<value_float>(val);
        }},
        {"safe", tojson},
        {"string", tojson},
        {"tojson", tojson},
    };
    return builtins;
}


const func_builtins & value_float_t::get_builtins() const {
    // Python's str() of a float, nan and inf stay as they are (tojson writes NaN and Infinity)
    static const func_handler tostring = [](const func_args & args) -> value {
        args.ensure_vals<value_float>();
        return mk_val<value_string>(float_repr(args.get_pos(0)->as_float()));
    };
    static const func_builtins builtins = {
        {"default", default_value},
        {"abs", [](const func_args & args) -> value {
            args.ensure_vals<value_float>();
            double val = args.get_pos(0)->as_float();
            return mk_val<value_float>(val < 0.0 ? -val : val);
        }},
        {"int", [](const func_args & args) -> value {
            args.ensure_vals<value_float>();
            int64_t val = float_to_int(args.get_pos(0)->as_float());
            return mk_val<value_int>(val);
        }},
        {"float", [](const func_args & args) -> value {
            args.ensure_vals<value_float>();
            return mk_val<value_float>(args.get_pos(0)->as_float());
        }},
        {"safe", tostring},
        {"string", tostring},
        {"tojson", tojson},
    };
    return builtins;
}

static bool string_startswith(const std::string & str, const std::string & prefix) {
    if (str.length() < prefix.length()) return false;
    return str.compare(0, prefix.length(), prefix) == 0;
}

static bool string_endswith(const std::string & str, const std::string & suffix) {
    if (str.length() < suffix.length()) return false;
    return str.compare(str.length() - suffix.length(), suffix.length(), suffix) == 0;
}

[[noreturn]] static value string_join_not_implemented(const func_args &) {
    throw not_implemented_exception("String join builtin not implemented");
}

const func_builtins & value_string_t::get_builtins() const {
    static const func_builtins builtins = {
        {"default", default_value},
        {"upper", [](const func_args & args) -> value {
            args.ensure_kwargs();
            args.ensure_count(1, 1);
            args.ensure_vals<value_string>();
            jinja::string str = args.get_pos(0)->as_string().uppercase();
            return mk_val<value_string>(str);
        }},
        {"lower", [](const func_args & args) -> value {
            args.ensure_kwargs();
            args.ensure_count(1, 1);
            args.ensure_vals<value_string>();
            jinja::string str = args.get_pos(0)->as_string().lowercase();
            return mk_val<value_string>(str);
        }},
        {"strip", [](const func_args & args) -> value {
            args.ensure_kwargs({"chars"});
            args.ensure_count(1, 2);
            value val_input = args.get_pos(0);
            if (!is_val<value_string>(val_input)) {
                throw raised_exception("strip() first argument must be a string");
            }
            value val_chars = args.get_kwarg_or_pos("chars", 1);
            if (val_chars->is_undefined()) {
                return mk_val<value_string>(args.get_pos(0)->as_string().strip(true, true));
            } else {
                return mk_val<value_string>(args.get_pos(0)->as_string().strip(true, true, val_chars->as_string().str()));
            }
        }},
        {"rstrip", [](const func_args & args) -> value {
            args.ensure_vals<value_string>();
            value val_chars = args.get_kwarg_or_pos("chars", 1);
            if (val_chars->is_undefined()) {
                return mk_val<value_string>(args.get_pos(0)->as_string().strip(false, true));
            } else {
                return mk_val<value_string>(args.get_pos(0)->as_string().strip(false, true, val_chars->as_string().str()));
            }
        }},
        {"lstrip", [](const func_args & args) -> value {
            args.ensure_vals<value_string>();
            value val_chars = args.get_kwarg_or_pos("chars", 1);
            if (val_chars->is_undefined()) {
                return mk_val<value_string>(args.get_pos(0)->as_string().strip(true, false));
            } else {
                return mk_val<value_string>(args.get_pos(0)->as_string().strip(true, false, val_chars->as_string().str()));
            }
        }},
        {"title", [](const func_args & args) -> value {
            args.ensure_kwargs();
            args.ensure_count(1, 1);
            args.ensure_vals<value_string>();
            jinja::string str = args.get_pos(0)->as_string().titlecase();
            return mk_val<value_string>(str);
        }},
        {"capitalize", [](const func_args & args) -> value {
            args.ensure_kwargs();
            args.ensure_count(1, 1);
            args.ensure_vals<value_string>();
            jinja::string str = args.get_pos(0)->as_string().capitalize();
            return mk_val<value_string>(str);
        }},
        {"length", [](const func_args & args) -> value {
            args.ensure_vals<value_string>();
            return mk_val<value_int>(utf8_chars(args.get_pos(0)->as_string().str()).size());
        }},
        {"startswith", [](const func_args & args) -> value {
            args.ensure_vals<value_string, value_string>();
            std::string str = args.get_pos(0)->as_string().str();
            std::string prefix = args.get_pos(1)->as_string().str();
            return mk_val<value_bool>(string_startswith(str, prefix));
        }},
        {"endswith", [](const func_args & args) -> value {
            args.ensure_vals<value_string, value_string>();
            std::string str = args.get_pos(0)->as_string().str();
            std::string suffix = args.get_pos(1)->as_string().str();
            return mk_val<value_bool>(string_endswith(str, suffix));
        }},
        {"split", [](const func_args & args) -> value {
            args.ensure_count(1, 3);
            value val_input = args.get_pos(0);
            if (!is_val<value_string>(val_input)) {
                throw raised_exception("split() first argument must be a string");
            }
            std::string str = val_input->as_string().str();
            // FIXME: Support non-specified delimiter (split on consecutive (no leading or trailing) whitespace)
            std::string delim = (args.count() > 1) ? args.get_pos(1)->as_string().str() : " ";
            if (delim.empty()) {
                throw raised_exception("empty separator");
            }
            int64_t maxsplit = (args.count() > 2) ? args.get_pos(2)->as_int() : -1;
            auto result = mk_val<value_array>();
            size_t pos = 0;
            std::string token;
            while ((pos = str.find(delim)) != std::string::npos && maxsplit != 0) {
                token = str.substr(0, pos);
                result->push_back(mk_val<value_string>(token));
                str.erase(0, pos + delim.length());
                --maxsplit;
            }
            auto res = mk_val<value_string>(str);
            res->val_str.mark_input_based_on(cast_val<value_string>(args.get_pos(0))->val_str);
            result->push_back(std::move(res));
            return result;
        }},
        {"rsplit", [](const func_args & args) -> value {
            args.ensure_count(1, 3);
            value val_input = args.get_pos(0);
            if (!is_val<value_string>(val_input)) {
                throw raised_exception("rsplit() first argument must be a string");
            }
            std::string str = val_input->as_string().str();
            // FIXME: Support non-specified delimiter (split on consecutive (no leading or trailing) whitespace)
            std::string delim = (args.count() > 1) ? args.get_pos(1)->as_string().str() : " ";
            if (delim.empty()) {
                throw raised_exception("empty separator");
            }
            int64_t maxsplit = (args.count() > 2) ? args.get_pos(2)->as_int() : -1;
            auto result = mk_val<value_array>();
            size_t pos = 0;
            std::string token;
            while ((pos = str.rfind(delim)) != std::string::npos && maxsplit != 0) {
                token = str.substr(pos + delim.length());
                result->push_back(mk_val<value_string>(token));
                str.erase(pos);
                --maxsplit;
            }
            auto res = mk_val<value_string>(str);
            res->val_str.mark_input_based_on(cast_val<value_string>(args.get_pos(0))->val_str);
            result->push_back(std::move(res));
            result->reverse();
            return result;
        }},
        {"replace", [](const func_args & args) -> value {
            args.ensure_vals<value_string, value_string, value_string, value_int>(true, true, true, false);
            std::string str = args.get_pos(0)->as_string().str();
            std::string old_str = args.get_pos(1)->as_string().str();
            std::string new_str = args.get_pos(2)->as_string().str();
            int64_t count = args.count() > 3 ? args.get_pos(3)->as_int() : -1;
            if (count > 0) {
                throw not_implemented_exception("String replace with count argument not implemented");
            }
            if (old_str != new_str) {
                size_t pos = 0;
                if (old_str.empty()) {
                    std::string new_res;
                    new_res.reserve(str.length() + new_str.length() * (str.length() + 1));
                    new_res += new_str;
                    for (const char c : str) {
                        new_res.push_back(c);
                        new_res += new_str;
                    }
                    str = new_res;
                } else {
                    while ((pos = str.find(old_str, pos)) != std::string::npos) {
                        str.replace(pos, old_str.length(), new_str);
                        pos += new_str.length();
                    }
                }
            }
            auto res = mk_val<value_string>(str);
            res->val_str.mark_input_based_on(cast_val<value_string>(args.get_pos(0))->val_str);
            return res;
        }},
        {"format", [](const func_args & args) -> value {
            value val_input = args.get_pos(0);
            if (!is_val<value_string>(val_input)) {
                throw raised_exception("format() first argument must be a string");
            }
            const jinja::string & fmt = val_input->as_string();
            const bool fmt_is_input = fmt.all_parts_are_input();

            const std::string str = fmt.str();
            jinja::string result;
            std::string literal;
            auto flush_literal = [&]() {
                if (!literal.empty()) {
                    result.parts.push_back({fmt_is_input, literal});
                    literal.clear();
                }
            };

            size_t arg_idx = 1; // positional args follow the format string
            for (size_t i = 0; i < str.size(); ++i) {
                if (str[i] != '{') {
                    literal += str[i];
                    continue;
                }
                if (i + 1 >= str.size() || str[i + 1] != '}') {
                    throw not_implemented_exception("format() only supports simple '{}' placeholders");
                }
                ++i;
                flush_literal();
                const jinja::string arg_str = args.get_pos(arg_idx++)->as_string();
                result.parts.insert(result.parts.end(), arg_str.parts.begin(), arg_str.parts.end());
            }
            flush_literal();
            return mk_val<value_string>(result);
        }},
        {"int", [](const func_args & args) -> value {
            value val_input   = args.get_pos(0);
            value val_default = args.get_kwarg_or_pos("default", 1);
            value val_base    = args.get_kwarg_or_pos("base",    2);
            const int base = val_base->is_undefined() ? 10 : val_base->as_int();
            if (base != 0 && (base < 2 || base > 36)) {
                // an out-of-range base makes std::stoi fail fast on the MSVC CRT instead of throwing
                throw raised_exception("int() base must be 0 or between 2 and 36");
            }
            if (is_val<value_string>(val_input) == false) {
                throw raised_exception("int() first argument must be a string");
            }
            std::string str = val_input->as_string().str();
            try {
                return mk_val<value_int>(std::stoi(str, nullptr, base));
            } catch (...) {
                return mk_val<value_int>(val_default->is_undefined() ? 0 : val_default->as_int());
            }
        }},
        {"float", [](const func_args & args) -> value {
            args.ensure_vals<value_string>();
            value val_default = args.get_kwarg_or_pos("default", 1);
            std::string str = args.get_pos(0)->as_string().str();
            try {
                return mk_val<value_float>(std::stod(str));
            } catch (...) {
                return mk_val<value_float>(val_default->is_undefined() ? 0.0 : val_default->as_float());
            }
        }},
        {"string", [](const func_args & args) -> value {
            // no-op
            args.ensure_vals<value_string>();
            return mk_val<value_string>(args.get_pos(0)->as_string());
        }},
        {"default", [](const func_args & args) -> value {
            value input = args.get_pos(0);
            if (!is_val<value_string>(input)) {
                throw raised_exception("default() first argument must be a string");
            }
            value default_val = mk_val<value_string>("");
            if (args.count() > 1 && !args.get_pos(1)->is_undefined()) {
                default_val = args.get_pos(1);
            }
            value boolean_val = args.get_kwarg_or_pos("boolean", 2); // undefined == false
            if (input->is_undefined() || (boolean_val->as_bool() && !input->as_bool())) {
                return default_val;
            } else {
                return input;
            }
        }},
        {"slice", [](const func_args & args) -> value {
            args.ensure_count(1, 4);
            args.ensure_vals<value_string, value_int, value_int, value_int>(true, true, false, false);

            auto arg0 = args.get_pos(1);
            auto arg1 = args.get_pos(2, mk_val<value_undefined>());
            auto arg2 = args.get_pos(3, mk_val<value_undefined>());

            int64_t start, stop, step;
            if (args.count() == 1) {
                start = 0;
                stop = arg0->as_int();
                step = 1;
            } else if (args.count() == 2) {
                start = arg0->as_int();
                stop = arg1->as_int();
                step = 1;
            } else {
                start = arg0->as_int();
                stop = arg1->as_int();
                step = arg2->as_int();
            }
            if (step == 0) {
                throw raised_exception("slice step cannot be zero");
            }
            auto input = args.get_pos(0);
            std::string sliced;
            for (const auto & ch : slice(utf8_chars(input->as_string().str()), start, stop, step)) sliced += ch;
            auto res = mk_val<value_string>(sliced);
            res->val_str.mark_input_based_on(input->as_string());
            return res;
        }},
        {"safe", [](const func_args & args) -> value {
            // no-op for now
            args.ensure_vals<value_string>();
            return args.get_pos(0);
        }},
        {"tojson", tojson},
        {"indent", [](const func_args &args) -> value {
            args.ensure_count(1, 4);
            value val_input  = args.get_pos(0);
            value val_width  = args.get_kwarg_or_pos("width", 1);
            const bool first = args.get_kwarg_or_pos("first", 2)->as_bool(); // undefined == false
            const bool blank = args.get_kwarg_or_pos("blank", 3)->as_bool(); // undefined == false
            if (!is_val<value_string>(val_input)) {
                throw raised_exception("indent() first argument must be a string");
            }
            std::string indent;
            if (is_val<value_int>(val_width)) {
                indent.assign(val_width->as_int(), ' ');
            } else if (is_val<value_string>(val_width)) {
                indent = val_width->as_string().str();
            } else {
                indent = "    ";
            }
            std::string indented;
            std::string input = val_input->as_string().str();
            std::istringstream iss = std::istringstream(input);
            std::string line;
            while (std::getline(iss, line)) {
                if (!indented.empty()) {
                    indented.push_back('\n');
                }
                if ((indented.empty() ? first : (!line.empty() || blank))) {
                    indented += indent;
                }
                indented += line;
            }
            if (!input.empty() && input.back() == '\n') {
                indented.push_back('\n');
                if (blank) {
                    indented += indent;
                }
            }

            auto res = mk_val<value_string>(indented);
            res->val_str.mark_input_based_on(val_input->as_string());
            return res;
        }},
        {"join", string_join_not_implemented},
    };
    return builtins;
}


const func_builtins & value_bool_t::get_builtins() const {
    static const func_handler tostring = [](const func_args & args) -> value {
        args.ensure_vals<value_bool>();
        bool val = args.get_pos(0)->as_bool();
        return mk_val<value_string>(val ? "True" : "False");
    };
    static const func_builtins builtins = {
        {"default", default_value},
        {"int", [](const func_args & args) -> value {
            args.ensure_vals<value_bool>();
            bool val = args.get_pos(0)->as_bool();
            return mk_val<value_int>(val ? 1 : 0);
        }},
        {"float", [](const func_args & args) -> value {
            args.ensure_vals<value_bool>();
            bool val = args.get_pos(0)->as_bool();
            return mk_val<value_float>(val ? 1.0 : 0.0);
        }},
        {"safe", tostring},
        {"string", tostring},
        {"tojson", tojson},
    };
    return builtins;
}

static value array_sum(const func_args & args) {
    args.ensure_kwargs({"attribute", "start"});
    args.ensure_count(1, 3);
    args.ensure_vals<value_array>();
    value undef     = mk_val<value_undefined>();
    value attribute = args.get_kwarg_or_pos("attribute", 1);
    value start     = args.get_kwarg_or_pos("start",     2);
    // same as the + operator: compute in double, int result if all operands are int
    bool   is_float = is_val<value_float>(start);
    double sum      = start->is_undefined() ? 0.0 : start->as_float();
    for (const auto & item : args.get_pos(0)->as_array()) {
        value v = attribute->is_undefined() ? item : py_attr_value(item, attribute, undef);
        if (v->is_undefined() && !attribute->is_undefined()) {
            throw raised_exception("sum: " + item->type() + " has no attribute '" + attribute->as_string().str() + "'");
        }
        if (!is_val<value_int>(v) && !is_val<value_float>(v)) {
            throw raised_exception("TypeError: sum: unsupported operand type " + v->type());
        }
        is_float = is_float || is_val<value_float>(v);
        sum += v->as_float();
    }
    return is_float ? value(mk_val<value_float>(sum)) : value(mk_val<value_int>(float_to_int(sum)));
}

const func_builtins & value_array_t::get_builtins() const {
    static const func_builtins builtins = {
        {"default", default_value},
        {"list", [](const func_args & args) -> value {
            args.ensure_vals<value_array>();
            const auto & arr = args.get_pos(0)->as_array();
            auto result = mk_val<value_array>();
            for (const auto& v : arr) {
                result->push_back(v);
            }
            return result;
        }},
        {"first", [](const func_args & args) -> value {
            args.ensure_vals<value_array>();
            const auto & arr = args.get_pos(0)->as_array();
            if (arr.empty()) {
                return mk_val<value_undefined>();
            }
            return arr[0];
        }},
        {"last", [](const func_args & args) -> value {
            args.ensure_vals<value_array>();
            const auto & arr = args.get_pos(0)->as_array();
            if (arr.empty()) {
                return mk_val<value_undefined>();
            }
            return arr[arr.size() - 1];
        }},
        {"length", [](const func_args & args) -> value {
            args.ensure_vals<value_array>();
            const auto & arr = args.get_pos(0)->as_array();
            return mk_val<value_int>(static_cast<int64_t>(arr.size()));
        }},
        {"slice", [](const func_args & args) -> value {
            args.ensure_count(1, 4);
            args.ensure_vals<value_array, value_int, value_int, value_int>(true, true, false, false);

            auto val  = args.get_pos(0);
            auto arg0 = args.get_pos(1);
            auto arg1 = args.get_pos(2, mk_val<value_undefined>());
            auto arg2 = args.get_pos(3, mk_val<value_undefined>());

            int64_t start, stop, step;
            if (args.count() == 1) {
                start = 0;
                stop = arg0->as_int();
                step = 1;
            } else if (args.count() == 2) {
                start = arg0->as_int();
                stop = arg1->as_int();
                step = 1;
            } else {
                start = arg0->as_int();
                stop = arg1->as_int();
                step = arg2->as_int();
            }
            if (step == 0) {
                throw raised_exception("slice step cannot be zero");
            }
            auto arr = slice(val->as_array(), start, stop, step);
            return is_val<value_tuple>(val) ? mk_val<value_tuple>(std::move(arr)) : mk_val<value_array>(std::move(arr));
        }},
        {"selectattr", select_or_reject<false, true>},
        {"select", select_or_reject<false, false>},
        {"rejectattr", select_or_reject<true, true>},
        {"reject", select_or_reject<true, false>},
        {"sum", array_sum},
        {"string", [](const func_args & args) -> value {
            args.ensure_vals<value_array>();
            if (args.ctx.is_get_stats) {
                // mark as used (recursively) for stats
                auto val_input = args.get_pos(0);
                value_t::stats_t::mark_used(val_input, true);
            }
            return mk_val<value_string>(value_to_string_repr(args.get_pos(0)));   // str() of a container is its repr, with [...] for a cycle
        }},
        {"tojson", tojson},
        {"map", [](const func_args & args) -> value {
            args.ensure_count(2);
            value val = args.get_pos(0);
            if (!is_val<value_array>(val)) {
                throw raised_exception("map: first argument must be an array");
            }
            if (!is_val<value_kwarg>(args.get_args().at(1))) {
                value filter = args.get_pos(1);
                if (val->as_array().empty()) return is_val<value_tuple>(val) ? value(mk_val<value_tuple>(std::vector<value>())) : value(mk_val<value_array>());   // the name is looked up with the first item
                if (!is_val<value_string>(filter)) {
                    throw raised_exception("TemplateRuntimeError: no filter named " + value_to_string_repr(filter));
                }
                auto out = mk_val<value_array>();
                func_args filter_args(args.ctx);
                const auto & all_args = args.get_args();
                for (size_t i = 2; i < all_args.size(); ++i) {
                    filter_args.push_back(all_args[i]);
                }
                const std::string filter_id = filter->as_string().str();
                if (!kj_filter_known(filter_id)) throw std::runtime_error("TemplateRuntimeError: no filter named '" + filter_id + "'");   // not a method name of the item
                auto arr = val->as_array();
                for (const auto & item : arr) {
                    out->push_back(apply_filter_by_name(args.ctx, filter_id, item, filter_args));
                }
                return is_val<value_tuple>(val) ? mk_val<value_tuple>(out->as_array()) : out;
            }
            value attribute = args.get_kwarg_or_pos("attribute", 1);
            value default_val = args.get_kwarg("default", mk_val<value_undefined>());
            auto out = mk_val<value_array>();
            auto arr = val->as_array();
            for (const auto & item : arr) {
                value attr_val = py_attr_value(item, attribute, default_val);
                out->push_back(attr_val);
            }
            return is_val<value_tuple>(val) ? mk_val<value_tuple>(out->as_array()) : out;
        }},
        {"append", [](const func_args & args) -> value {
            args.ensure_count(2);
            if (!is_val<value_array>(args.get_pos(0))) {
                throw raised_exception("append: first argument must be an array");
            }
            const value_array_t * arr = cast_val<value_array>(args.get_pos(0));
            // need to use const_cast here to modify the array
            value_array_t * arr_editable = const_cast<value_array_t *>(arr);
            arr_editable->push_back(args.get_pos(1));
            return args.get_pos(0);
        }},
        {"pop", [](const func_args & args) -> value {
            args.ensure_count(1, 2);
            args.ensure_vals<value_array, value_int>(true, false);
            int64_t index = args.count() == 2 ? args.get_pos(1)->as_int() : -1;
            const value_array_t * arr = cast_val<value_array>(args.get_pos(0));
            // need to use const_cast here to modify the array
            value_array_t * arr_editable = const_cast<value_array_t *>(arr);
            return arr_editable->pop_at(index);
        }},
        {"reverse", [](const func_args & args) -> value {
            args.ensure_vals<value_array>();
            value val = args.get_pos(0);
            std::vector<value> arr = val->as_array(); // copy
            std::reverse(arr.begin(), arr.end());
            return is_val<value_tuple>(val) ? mk_val<value_tuple>(std::move(arr)) : mk_val<value_array>(std::move(arr));
        }},
    };
    return builtins;
}

[[noreturn]] static value object_join_not_implemented(const func_args &) {
    throw not_implemented_exception("object join not implemented");
}

const func_builtins & value_object_t::get_builtins() const {
    if (!has_builtins) {
        static const func_builtins no_builtins = {};
        return no_builtins;
    }

    static const func_builtins builtins = {
        // {"default", default_value}, // cause issue with gpt-oss
        {"get", [](const func_args & args) -> value {
            args.ensure_count(2, 3);
            if (!is_val<value_object>(args.get_pos(0))) {
                throw raised_exception("get: first argument must be an object");
            }
            if (!is_val<value_string>(args.get_pos(1))) {
                throw raised_exception("get: second argument must be a string (key)");
            }
            value default_val = mk_val<value_none>();
            if (args.count() == 3) {
                default_val = args.get_pos(2);
            }
            const value obj = args.get_pos(0);
            const value key = args.get_pos(1);
            return obj->at(key, default_val);
        }},
        {"keys", [](const func_args & args) -> value {
            args.ensure_vals<value_object>();
            const auto & obj = args.get_pos(0)->as_ordered_object();
            auto result = mk_val<value_array>();
            for (const auto & pair : obj) {
                result->push_back(pair.first);
            }
            return result;
        }},
        {"list", [](const func_args & args) -> value {
            args.ensure_vals<value_object>();
            const auto & obj = args.get_pos(0)->as_ordered_object();
            auto result = mk_val<value_array>();
            for (const auto & pair : obj) {
                result->push_back(pair.first);
            }
            return result;
        }},
        {"values", [](const func_args & args) -> value {
            args.ensure_vals<value_object>();
            const auto & obj = args.get_pos(0)->as_ordered_object();
            auto result = mk_val<value_array>();
            for (const auto & pair : obj) {
                result->push_back(pair.second);
            }
            return result;
        }},
        {"items", [](const func_args & args) -> value {
            args.ensure_vals<value_object>();
            const auto & obj = args.get_pos(0)->as_ordered_object();
            auto result = mk_val<value_array>();
            for (const auto & pair : obj) {
                auto item = mk_val<value_tuple>(pair);
                result->push_back(std::move(item));
            }
            return result;
        }},
        {"tojson", tojson},
        {"string", [](const func_args & args) -> value {
            args.ensure_vals<value_object>();
            if (args.ctx.is_get_stats) {
                // mark as used (recursively) for stats
                auto val_input = args.get_pos(0);
                value_t::stats_t::mark_used(val_input, true);
            }
            return mk_val<value_string>(value_to_string_repr(args.get_pos(0)));   // str() of a container is its repr, with [...] for a cycle
        }},
        {"length", [](const func_args & args) -> value {
            args.ensure_vals<value_object>();
            const auto & obj = args.get_pos(0)->as_ordered_object();
            return mk_val<value_int>(static_cast<int64_t>(obj.size()));
        }},
        {"tojson", [](const func_args & args) -> value {
            args.ensure_vals<value_object>();
            // use global to_json
            return global_builtins().at("tojson")(args);
        }},
        {"dictsort", [](const func_args & args) -> value {
            value val_input   = args.get_pos(0);
            value val_case    = args.get_kwarg_or_pos("case_sensitive", 1);
            value val_by      = args.get_kwarg_or_pos("by",             2);
            value val_reverse = args.get_kwarg_or_pos("reverse",        3);
            // FIXME: sorting is currently always case sensitive
            //const bool case_sensitive = val_case->as_bool(); // undefined == false
            const bool reverse = val_reverse->as_bool(); // undefined == false
            const bool by_value = is_val<value_string>(val_by) && val_by->as_string().str() == "value" ? true : false;
            auto result = mk_val<value_object>(val_input); // copy
            std::sort(result->val_obj.begin(), result->val_obj.end(), [&](const auto & a, const auto & b) {
                if (by_value) {
                    return value_compare(a.second, b.second, reverse ? value_compare_op::gt : value_compare_op::lt);
                } else {
                    return value_compare(a.first, b.first, reverse ? value_compare_op::gt : value_compare_op::lt);
                }
            });
            return result;
        }},
        {"join", object_join_not_implemented},
    };
    return builtins;
}

const func_builtins & value_none_t::get_builtins() const {
    static const func_handler tostring = [](const func_args &) -> value {
        return mk_val<value_string>("None");
    };
    static const func_builtins builtins = {
        {"default", default_value},
        {"tojson", tojson},
        {"string", tostring},
        {"safe", tostring},
        {"items", empty_value_fn<value_array>},
        {"map", empty_value_fn<value_array>},
        {"reject", empty_value_fn<value_array>},
        {"rejectattr", empty_value_fn<value_array>},
        {"select", empty_value_fn<value_array>},
        {"selectattr", empty_value_fn<value_array>},
        {"unique", empty_value_fn<value_array>},
    };
    return builtins;
}


const func_builtins & value_undefined_t::get_builtins() const {
    static const func_builtins builtins = {
        {"default", default_value},
        {"capitalize", empty_value_no_args_fn<value_string>},
        {"first", empty_value_fn<value_undefined>},
        {"items", empty_value_fn<value_array>},
        {"join", [](const func_args & args) -> value {
            args.ensure_kwargs({"d", "attribute"});
            args.ensure_count(1, 3);
            return empty_value_fn<value_string>(args);
        }},
        {"last", empty_value_fn<value_undefined>},
        {"length", empty_value_fn<value_int>},
        {"list", empty_value_fn<value_array>},
        {"lower", empty_value_no_args_fn<value_string>},
        {"map", empty_value_fn<value_array>},
        {"max", empty_value_fn<value_undefined>},
        {"min", empty_value_fn<value_undefined>},
        {"reject", empty_value_fn<value_array>},
        {"rejectattr", empty_value_fn<value_array>},
        {"replace", empty_value_fn<value_string>},
        {"reverse", empty_value_fn<value_array>},
        {"safe", empty_value_fn<value_string>},
        {"select", empty_value_fn<value_array>},
        {"selectattr", empty_value_fn<value_array>},
        {"sort", empty_value_fn<value_array>},
        {"string", empty_value_fn<value_string>},
        {"strip", [](const func_args & args) -> value {
            args.ensure_kwargs({"chars"});
            args.ensure_count(1, 2);
            return empty_value_fn<value_string>(args);
        }},
        {"sum", empty_value_fn<value_int>},
        {"title", empty_value_no_args_fn<value_string>},
        {"truncate", empty_value_fn<value_string>},
        {"unique", empty_value_fn<value_array>},
        {"upper", empty_value_no_args_fn<value_string>},
        {"wordcount", empty_value_fn<value_int>},
    };
    return builtins;
}


//////////////////////////////////


// compare operator for value_t
bool value_compare(const value & a, const value & b, value_compare_op op) {
    auto cmp = [&]() {
        // compare numeric types
        if ((is_val<value_int>(a) || is_val<value_float>(a)) &&
            (is_val<value_int>(b) || is_val<value_float>(b))){
            try {
                if (op == value_compare_op::eq) {
                    return a->as_float() == b->as_float();
                } else if (op == value_compare_op::ge) {
                    return a->as_float() >= b->as_float();
                } else if (op == value_compare_op::gt) {
                    return a->as_float() > b->as_float();
                } else if (op == value_compare_op::lt) {
                    return a->as_float() < b->as_float();
                } else if (op == value_compare_op::ne) {
                    return a->as_float() != b->as_float();
                } else {
                    throw std::runtime_error("Unsupported comparison operator for numeric types");
                }
            } catch (...) {}
        }
        // compare string and number
        // TODO: not sure if this is the right behavior
        if ((is_val<value_string>(b) && (is_val<value_int>(a) || is_val<value_float>(a))) ||
            (is_val<value_string>(a) && (is_val<value_int>(b) || is_val<value_float>(b))) ||
            (is_val<value_string>(a) && is_val<value_string>(b))) {
            try {
                if (op == value_compare_op::eq) {
                    return a->as_string().str() == b->as_string().str();
                } else if (op == value_compare_op::ge) {
                    return a->as_string().str() >= b->as_string().str();
                } else if (op == value_compare_op::gt) {
                    return a->as_string().str() > b->as_string().str();
                } else if (op == value_compare_op::lt) {
                    return a->as_string().str() < b->as_string().str();
                } else if (op == value_compare_op::ne) {
                    return a->as_string().str() != b->as_string().str();
                } else {
                    throw std::runtime_error("Unsupported comparison operator for string/number types");
                }
            } catch (...) {}
        }
        // compare boolean simple
        if (is_val<value_bool>(a) && is_val<value_bool>(b)) {
            if (op == value_compare_op::eq) {
                return a->as_bool() == b->as_bool();
            } else if (op == value_compare_op::ne) {
                return a->as_bool() != b->as_bool();
            } else {
                throw std::runtime_error("Unsupported comparison operator for bool type");
            }
        }
        // compare by type
        if (a->type() != b->type()) {
            return false;
        }
        return false;
    };
    auto result = cmp();
    JJ_DEBUG("Comparing types: %s and %s result=%d", a->type().c_str(), b->type().c_str(), result);
    return result;
}

// a float as Python's repr() and str() write it: the shortest digits that read back as the same value
std::string float_repr(double val) {
    if (!std::isfinite(val)) {
        return std::isnan(val) ? "nan" : val < 0 ? "-inf" : "inf";
    }
    const double mag = std::fabs(val);

    // at a power of 2 the gap to the value below is half the gap above, the nearest digits can miss while the next ones up read back
    int exp2 = 0;
    const bool is_pow2 = std::frexp(mag, &exp2) == 0.5;

    // a normal double has at most one decimal of up to DBL_DIG digits that reads back as it, the search can start at DBL_DIG digits
    // 17 digits always read back
    std::string digits;
    int exp10 = 0;
    for (int prec = mag < DBL_MIN ? 0 : DBL_DIG - 1; digits.empty(); prec++) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%.*e", prec, mag);
        const char * e = std::strchr(buf, 'e');
        // only the digits, the decimal point depends on the locale
        std::string d(buf, e - buf);
        d.erase(std::remove_if(d.begin(), d.end(), [](char c) { return c < '0' || c > '9'; }), d.end());
        exp10 = std::atoi(e + 1);
        const auto reads_back = [&](const std::string & cand) {
            return std::strtod((cand + "e" + std::to_string(exp10 - prec)).c_str(), nullptr) == mag;
        };
        if (prec == 16 || reads_back(d)) {
            digits = d;
        } else if (is_pow2 && d.back() != '9') {
            // a last digit 9 is not bumped (it would carry): no power of 2, from 2^-1074 to 2^1023, needs it
            d.back()++;
            if (reads_back(d)) {
                digits = d;
            }
        }
    }
    while (digits.size() > 1 && digits.back() == '0') {
        digits.pop_back();
    }

    // fixed notation for 1e-4 <= |val| < 1e16, else d.ddde+XX
    const int n     = static_cast<int>(digits.size());
    const int point = exp10 + 1; // number of digits before the decimal point
    std::string out = std::signbit(val) ? "-" : "";
    if (point > -4 && point <= 16) {
        if (point <= 0) {
            out += "0." + std::string(-point, '0') + digits;
        } else if (point >= n) {
            out += digits + std::string(point - n, '0') + ".0";
        } else {
            out += digits.substr(0, point) + "." + digits.substr(point);
        }
    } else {
        char buf[16];
        snprintf(buf, sizeof(buf), "e%c%02d", exp10 < 0 ? '-' : '+', std::abs(exp10));
        out += digits.substr(0, 1) + (n > 1 ? "." + digits.substr(1) : "") + buf;
    }
    return out;
}

// a float as json.dumps writes it: nan and inf as NaN and Infinity, which are not valid JSON
static std::string float_json(double val) {
    if (std::isnan(val)) {
        return "NaN";
    }
    if (std::isinf(val)) {
        return val < 0 ? "-Infinity" : "Infinity";
    }
    return float_repr(val);
}

// recursively convert value to JSON string
// TODO: avoid circular references
static void value_to_json_internal(std::ostringstream & oss, const value & val, int curr_lvl, const std::string * unit, const std::string_view item_sep, const std::string_view key_sep, bool sort_keys) {
    // `unit` is json.dumps' indent as the string it repeats per level (nullptr: compact, no newlines)
    auto indent_str = [unit, curr_lvl]() -> std::string {
        std::string r;
        if (unit) for (int k = 0; k < curr_lvl; k++) r += *unit;
        return r;
    };
    auto newline = [unit]() -> std::string {
        return unit ? "\n" : "";
    };

    if (is_val<value_none>(val) || val->is_undefined()) {
        oss << "null";
    } else if (is_val<value_bool>(val)) {
        oss << (val->as_bool() ? "true" : "false");
    } else if (is_val<value_int>(val)) {
        oss << val->as_int();
    } else if (is_val<value_float>(val)) {
        oss << float_json(val->as_float());
    } else if (is_val<value_string>(val)) {
        oss << "\"";
        for (char c : val->as_string().str()) {
            switch (c) {
                case '"': oss << "\\\""; break;
                case '\\': oss << "\\\\"; break;
                case '\b': oss << "\\b"; break;
                case '\f': oss << "\\f"; break;
                case '\n': oss << "\\n"; break;
                case '\r': oss << "\\r"; break;
                case '\t': oss << "\\t"; break;
                default:
                    if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) == 0x7f) {   // json.dumps escapes everything outside ' '..'~'
                        char buf[7];
                        snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned char>(c));
                        oss << buf;
                    } else {
                        oss << c;
                    }
            }
        }
        oss << "\"";
    } else if ((is_val<value_array>(val) || is_val<value_object>(val)) && curr_lvl >= JINJA_RECURSIVE_LIMIT) {
        throw std::runtime_error("value is nested more than " + std::to_string(JINJA_RECURSIVE_LIMIT) + " levels deep");
    } else if (is_val<value_array>(val)) {
        const auto & arr = val->as_array();
        oss << "[";
        if (!arr.empty()) {
            oss << newline();
            for (size_t i = 0; i < arr.size(); ++i) {
                oss << indent_str() << (unit ? *unit : std::string());
                value_to_json_internal(oss, arr[i], curr_lvl + 1, unit, item_sep, key_sep, sort_keys);
                if (i < arr.size() - 1) {
                    oss << item_sep;
                }
                oss << newline();
            }
            oss << indent_str();
        }
        oss << "]";
    } else if (is_val<value_object>(val)) {
        const auto & obj = val->as_ordered_object(); // IMPORTANT: need to keep exact order
        std::vector<std::pair<std::string, value>> items;
        items.reserve(obj.size());
        for (const auto & pair : obj) {
            // json.dumps: a str key as it is, int/float/bool/None keys as their JSON text, any other key (a tuple) is a TypeError
            const value & k = pair.first;
            std::string ks;
            if (is_val<value_float>(k)) ks = float_json(k->as_float());
            else if (is_val<value_bool>(k)) ks = k->as_bool() ? "true" : "false";
            else if (is_val<value_none>(k)) ks = "null";
            else if (is_val<value_string>(k) || is_val<value_int>(k)) ks = k->as_string().str();
            else throw std::runtime_error("TypeError: keys must be str, int, float, bool or None, not " + py_type_name(k));
            items.emplace_back(ks, pair.second);
        }
        if (sort_keys) {
            // python json.dumps(sort_keys=True) sorts the ORIGINAL keys: numbers by value (10 after 9), str by code point (UTF-8 byte
            // order is the same), a str against a number or None against anything is a TypeError
            std::vector<size_t> order(obj.size());
            for (size_t i = 0; i < order.size(); i++) order[i] = i;
            std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return py_compare(obj[a].first, obj[b].first) < 0; });
            std::vector<std::pair<std::string, value>> sorted;
            for (size_t i : order) sorted.push_back(items[i]);
            items = std::move(sorted);
        }
        oss << "{";
        if (!items.empty()) {
            oss << newline();
            size_t i = 0;
            for (const auto & [key, item] : items) {
                oss << indent_str() << (unit ? *unit : std::string());
                value_to_json_internal(oss, mk_val<value_string>(key), curr_lvl + 1, unit, item_sep, key_sep, sort_keys);
                oss << key_sep;
                value_to_json_internal(oss, item, curr_lvl + 1, unit, item_sep, key_sep, sort_keys);
                if (i < items.size() - 1) {
                    oss << item_sep;
                }
                oss << newline();
                ++i;
            }
            oss << indent_str();
        }
        oss << "}";
    } else {
        oss << "null";
    }
}

std::string value_to_json_unit(const value & val, const std::string * unit, const std::string_view item_sep, const std::string_view key_sep, bool sort_keys) {
    std::ostringstream oss;
    value_to_json_internal(oss, val, 0, unit, item_sep, key_sep, sort_keys);
    JJ_DEBUG("value_to_json: result=%s", oss.str().c_str());
    return oss.str();
}

std::string value_to_json(const value & val, int indent, const std::string_view item_sep, const std::string_view key_sep, bool sort_keys) {
    std::ostringstream oss;
    const std::string unit = indent > 0 ? std::string(static_cast<size_t>(indent), ' ') : std::string();
    value_to_json_internal(oss, val, 0, indent >= 0 ? &unit : nullptr, item_sep, key_sep, sort_keys);
    JJ_DEBUG("value_to_json: result=%s", oss.str().c_str());
    return oss.str();
}

// Python's repr() of a str: single quotes unless the text has a ' and no ", backslash escapes for the quote used,
// \\, \n, \r, \t, \xNN for other ASCII control characters and C1 controls, \xa0 and \xad, \uNNNN for the
// well-known non-printable Unicode ranges (spaces and format characters); everything else is copied as UTF-8.
// Not a full Unicode category table: an exotic unassigned code point is printed as is.
static std::string py_quote(const std::string & s) {
    const bool has_sq = s.find('\'') != std::string::npos;
    const bool has_dq = s.find('"') != std::string::npos;
    const char q = (has_sq && !has_dq) ? '"' : '\'';
    std::string out(1, q);
    char buf[16];
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            if (c == static_cast<unsigned char>(q) || c == '\\') { out += '\\'; out += static_cast<char>(c); }
            else if (c == '\n') out += "\\n";
            else if (c == '\r') out += "\\r";
            else if (c == '\t') out += "\\t";
            else if (c < 0x20 || c == 0x7f) { snprintf(buf, sizeof(buf), "\\x%02x", c); out += buf; }
            else out += static_cast<char>(c);
            i++;
            continue;
        }
        const auto parsed = common_parse_utf8_codepoint(s, i);
        if (parsed.status != utf8_parse_result::SUCCESS || parsed.bytes_consumed == 0) {   // not valid UTF-8: keep the byte
            out += s[i++];
            continue;
        }
        const uint32_t cp = parsed.codepoint;
        if (py_cp_nonprintable(cp)) {
            if (cp <= 0xff) snprintf(buf, sizeof(buf), "\\x%02x", cp);
            else if (cp <= 0xffff) snprintf(buf, sizeof(buf), "\\u%04x", cp);
            else snprintf(buf, sizeof(buf), "\\U%08x", cp);
            out += buf;
        } else {
            out.append(s, i, parsed.bytes_consumed);
        }
        i += parsed.bytes_consumed;
    }
    out += q;
    return out;
}

// str.isprintable()'s verdict for one code point above ASCII, as far as kjinja knows: the control, separator and format characters
// (exact below U+0250); unassigned and private-use code points above that are taken for printable (Python escapes them)
bool py_cp_nonprintable(uint32_t cp) {
    // the Cf (format) and Co (private use) code points above U+024F, as Unicode 15 has them
    if ((cp >= 0x600 && cp <= 0x605) || cp == 0x61c || cp == 0x6dd || cp == 0x70f || cp == 0x890 || cp == 0x891 || cp == 0x8e2 ||
        (cp >= 0xe000 && cp <= 0xf8ff) || (cp >= 0xfff9 && cp <= 0xfffb) || cp == 0x110bd || cp == 0x110cd || (cp >= 0x13430 && cp <= 0x1343f) ||
        (cp >= 0x1bca0 && cp <= 0x1bca3) || (cp >= 0x1d173 && cp <= 0x1d17a) || cp == 0xe0001 || (cp >= 0xe0020 && cp <= 0xe007f) ||
        (cp >= 0xf0000 && cp <= 0xffffd) || (cp >= 0x100000 && cp <= 0x10fffd)) return true;
    return (cp >= 0x80 && cp <= 0xa0) || cp == 0xad || (cp >= 0x2000 && cp <= 0x200f) ||
           (cp >= 0x2028 && cp <= 0x202f) || (cp >= 0x205f && cp <= 0x206f) || cp == 0x3000 ||
           cp == 0xfeff || cp == 0x1680 || cp == 0x180e;
}

std::string value_to_string_repr(const value & val) {
    if (is_val<value_string>(val)) {
        return py_quote(val->as_string().str());
    } else if (val->is_undefined()) {
        return "Undefined";
    } else if (is_val<value_int>(val) || is_val<value_float>(val) || is_val<value_bool>(val) || is_val<value_none>(val) ||
               is_val<value_array>(val) || is_val<value_object>(val)) {
        // the containers' as_string() calls this again for every item; a list that contains itself ends at the guard
        // Python writes [...] / {...} for a container met again inside itself
        static std::vector<const value_t *> printing;
        if (is_val<value_array>(val) || is_val<value_object>(val)) {
            for (const value_t * p : printing) {
                if (p == val.get()) {
                    if (is_val<value_object>(val)) return cast_val<value_object>(val)->is_namespace ? "<Namespace {...}>" : "{...}";
                    return val->kind == value_kind::TUPLE ? "(...)" : "[...]";
                }
            }
        }
        struct pushed {
            bool on;
            explicit pushed(const value & v) : on(is_val<value_array>(v) || is_val<value_object>(v)) { if (on) printing.push_back(v.get()); }
            ~pushed() { if (on) printing.pop_back(); }
        } pu(val);
        static int depth = 0;
        struct guard {
            guard() { if (++depth > JINJA_RECURSIVE_LIMIT) { depth = 0; throw std::runtime_error("value is nested more than " + std::to_string(JINJA_RECURSIVE_LIMIT) + " levels deep"); } }
            ~guard() { if (depth > 0) depth--; }
        } g;
        return val->as_string().str();
    }
    return val->as_repr();
}

std::string value_to_py_str(const value & val) {
    if (is_val<value_string>(val)) {
        return val->as_string().str();
    }
    if (val->is_undefined()) {
        return "";
    }
    return value_to_string_repr(val);
}

// stats utility
void value_t::stats_t::mark_used(const value & val, bool deep, int depth) {
    val->stats.used = true;
    if (deep && (is_val<value_array>(val) || is_val<value_object>(val)) && depth >= JINJA_RECURSIVE_LIMIT) {
        throw std::runtime_error("value is nested more than " + std::to_string(JINJA_RECURSIVE_LIMIT) + " levels deep");
    }
    if (deep) {
        if (is_val<value_array>(val)) {
            for (auto & item : val->as_array()) {
                mark_used(item, deep, depth + 1);
            }
        } else if (is_val<value_object>(val)) {
            for (auto & pair : val->as_ordered_object()) {
                mark_used(pair.first, deep, depth + 1);
                mark_used(pair.second, deep, depth + 1);
            }
        }
    }
}

} // namespace jinja
