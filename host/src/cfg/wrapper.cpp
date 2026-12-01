// SPDX-License-Identifier: GPL-3.0-only
#include "ph/cfg/wrapper.h"

#include "ph/cfg/pyrules.h"
#include "ph/gcode_rt/py_num.h"

#include <algorithm>

namespace ph::cfg {

namespace {
std::string key_of(std::string_view s, std::string_view o) {
    std::string k(s);
    k += '\0';
    k += o;
    return k;
}
struct ParseFail {};  // a non-configparser exception inside a parser (ValueError, IndexError ...)

std::string q(std::string_view s) { return std::string(s); }
}  // namespace

// ---- AccessTracker

void AccessTracker::note(std::string_view section, std::string_view option, PyVal v) {
    std::string s = ascii_lower(section), o = ascii_lower(option);
    std::string k = key_of(s, o);
    auto it = index_.find(k);
    if (it != index_.end()) {
        items_[it->second].second = std::move(v);
        return;
    }
    index_.emplace(std::move(k), items_.size());
    items_.push_back({{std::move(s), std::move(o)}, std::move(v)});
}

bool AccessTracker::contains(std::string_view section_lower, std::string_view option_lower) const {
    return index_.count(key_of(section_lower, option_lower)) != 0;
}

void AccessTracker::clear() {
    items_.clear();
    index_.clear();
}

// ---- DeprecationLog

void DeprecationLog::rebuild() {
    status_ = runtime_;
    for (const Rec& r : recs_) {
        Warning w;
        w.type = r.value ? "deprecated_value" : "deprecated_option";
        w.value = r.value;
        w.message = r.msg;
        w.section = r.section;
        w.option = r.option;
        status_.push_back(std::move(w));
    }
}

void DeprecationLog::runtime_warning(std::string msg) {
    Warning w;
    w.type = "runtime_warning";
    w.message = std::move(msg);
    runtime_.push_back(std::move(w));
    rebuild();
}

void DeprecationLog::deprecate(std::string section, std::string option, std::optional<std::string> value, std::string msg) {
    for (Rec& r : recs_) {
        if (r.section == section && r.option == option && r.value == value) {
            if (r.msg == msg) return;
            r.msg = std::move(msg);
            rebuild();
            return;
        }
    }
    recs_.push_back({std::move(section), std::move(option), std::move(value), std::move(msg)});
    rebuild();
}

// ---- ConfigWrapper

ConfigWrapper::ConfigWrapper(const ConfigStore& st, AccessTracker& tr, std::string section, DeprecationLog* dep)
    : store_(&st), tracker_(&tr), section_(std::move(section)), dep_(dep) {}

// _get_wrapper, configfile.py:29-60.
template <class Parser>
PyVal ConfigWrapper::get_wrapper(Parser parser, std::string_view option, const Dflt& d, const Bounds& b, bool note_valid) {
    if (!store_->has_option(section_, option)) {
        if (d) {
            if (note_valid && d->kind != PyVal::Kind::None) tracker_->note(section_, option, *d);
            return *d;
        }
        throw ConfigError("Option '" + q(option) + "' in section '" + section_ + "' must be specified");
    }
    PyVal v;
    try {
        auto raw = store_->get_raw(section_, option);
        if (!raw) throw ConfigError("No section: " + py_repr_str(section_).text);  // NoSectionError (section "")
        v = parser(*raw);
    } catch (const ConfigError&) {
        throw;
    } catch (const ParseFail&) {
        throw ConfigError("Unable to parse option '" + q(option) + "' in section '" + section_ + "'");
    }
    if (note_valid) tracker_->note(section_, option, v);
    auto text = [&](const char* what, const PyNum& n) {
        return ConfigError("Option '" + q(option) + "' in section '" + section_ + "' " + what + " " + n.to_str());
    };
    auto cmp = [&](const PyNum& n) { return py_num_cmp(v, n); };
    if (b.minval && cmp(*b.minval) == -1) throw text("must have minimum of", *b.minval);
    if (b.maxval && cmp(*b.maxval) == 1) throw text("must have maximum of", *b.maxval);
    if (b.above) {
        int c = cmp(*b.above);
        if (c == -1 || c == 0) throw text("must be above", *b.above);
    }
    if (b.below) {
        int c = cmp(*b.below);
        if (c == 0 || c == 1) throw text("must be below", *b.below);
    }
    return v;
}

PyVal ConfigWrapper::get(std::string_view option, const Dflt& d, bool note_valid) {
    return get_wrapper([](std::string_view s) { return PyVal::str(std::string(s)); }, option, d, Bounds{}, note_valid);
}

PyVal ConfigWrapper::getint(std::string_view option, const Dflt& d, std::optional<PyNum> minval, std::optional<PyNum> maxval, bool note_valid) {
    Bounds b;
    b.minval = minval;
    b.maxval = maxval;
    return get_wrapper(
        [](std::string_view s) {
            int64_t i;
            if (!ph::gc::py_int(s, i)) throw ParseFail{};
            return PyVal::integer(i);
        },
        option, d, b, note_valid);
}

PyVal ConfigWrapper::getfloat(std::string_view option, const Dflt& d, std::optional<PyNum> minval, std::optional<PyNum> maxval,
                              std::optional<PyNum> above, std::optional<PyNum> below, bool note_valid) {
    Bounds b{minval, maxval, above, below};
    return get_wrapper(
        [](std::string_view s) {
            double f;
            if (!ph::gc::py_float(s, f)) throw ParseFail{};
            return PyVal::real(f);
        },
        option, d, b, note_valid);
}

PyVal ConfigWrapper::getboolean(std::string_view option, const Dflt& d, bool note_valid) {
    return get_wrapper(
        [](std::string_view s) {
            std::string l = ascii_lower(s);  // value.lower() (no strip); no boolean state contains a letter whose Unicode lower-case is ASCII from non-ASCII
            if (l == "1" || l == "yes" || l == "true" || l == "on") return PyVal::boolean(true);
            if (l == "0" || l == "no" || l == "false" || l == "off") return PyVal::boolean(false);
            throw ParseFail{};  // ValueError('Not a boolean')
        },
        option, d, Bounds{}, note_valid);
}

PyVal ConfigWrapper::getchoice(std::string_view option, const std::vector<std::pair<PyVal, PyVal>>& choices, const Dflt& d, bool note_valid) {
    PyVal c;
    if (!choices.empty() && choices.front().first.kind == PyVal::Kind::Int) c = getint(option, d, {}, {}, note_valid);
    else c = get(option, d, note_valid);
    for (const auto& kv : choices)
        if (py_eq(c, kv.first)) return kv.second;
    throw ConfigError("Choice '" + c.to_str() + "' for option '" + q(option) + "' in section '" + section_ + "' is not a valid choice");
}

namespace {
std::vector<std::string_view> split_on(std::string_view v, std::string_view sep) {  // str.split(sep), sep not empty
    std::vector<std::string_view> out;
    size_t pos = 0;
    for (;;) {
        size_t k = v.find(sep, pos);
        if (k == std::string_view::npos) {
            out.push_back(v.substr(pos));
            return out;
        }
        out.push_back(v.substr(pos, k - pos));
        pos = k + sep.size();
    }
}

// lparser of getlists (configfile.py:87-100)
PyVal lparser(std::string_view value, size_t pos, const std::vector<std::string>& seps, std::optional<int> count, ElemKind elem,
              std::string_view option, const std::string& section) {
    std::vector<std::string_view> parts;
    if (!py_strip(value).empty()) {
        if (seps[pos].empty()) throw ParseFail{};  // ValueError: empty separator
        for (std::string_view p : split_on(value, seps[pos])) parts.push_back(py_strip(p));
    }
    std::vector<PyVal> out;
    if (pos) {
        for (std::string_view p : parts)
            if (!p.empty()) out.push_back(lparser(p, pos - 1, seps, count, elem, option, section));
        return PyVal::tuple(std::move(out));
    }
    for (std::string_view p : parts) {
        if (elem == ElemKind::Str) {
            out.push_back(PyVal::str(std::string(p)));
        } else if (elem == ElemKind::Int) {
            int64_t i;
            if (!ph::gc::py_int(p, i)) throw ParseFail{};
            out.push_back(PyVal::integer(i));
        } else {
            double f;
            if (!ph::gc::py_float(p, f)) throw ParseFail{};
            out.push_back(PyVal::real(f));
        }
    }
    if (count && static_cast<long long>(out.size()) != *count)
        throw ConfigError("Option '" + std::string(option) + "' in section '" + section + "' must have " + std::to_string(*count) + " elements");
    return PyVal::tuple(std::move(out));
}
}  // namespace

PyVal ConfigWrapper::getlists(std::string_view option, const Dflt& d, const std::vector<std::string>& seps, std::optional<int> count,
                              ElemKind elem, bool note_valid) {
    return get_wrapper(
        [&](std::string_view s) {
            if (seps.empty()) throw ParseFail{};  // seps[len(seps) - 1]: IndexError
            return lparser(s, seps.size() - 1, seps, count, elem, option, section_);
        },
        option, d, Bounds{}, note_valid);
}

PyVal ConfigWrapper::getlist(std::string_view option, const Dflt& d, std::string sep, std::optional<int> count, bool note_valid) {
    return getlists(option, d, {std::move(sep)}, count, ElemKind::Str, note_valid);
}

ConfigWrapper ConfigWrapper::getsection(std::string_view section) const {
    return ConfigWrapper(*store_, *tracker_, std::string(section), dep_);
}

bool ConfigWrapper::has_section(std::string_view section) const { return store_->has_section(section); }

std::vector<ConfigWrapper> ConfigWrapper::get_prefix_sections(std::string_view prefix) const {
    std::vector<ConfigWrapper> out;
    for (const SectionRec& s : store_->sections()) {
        std::string_view n = store_->name_of(s);
        if (n.substr(0, prefix.size()) == prefix) out.push_back(getsection(n));
    }
    return out;
}

std::vector<std::string> ConfigWrapper::get_prefix_options(std::string_view prefix) const {
    if (!store_->has_section(section_)) throw ConfigError("No section: " + py_repr_str(section_).text);
    std::vector<std::string_view> opts;
    store_->options(section_, opts);
    std::vector<std::string> out;
    for (std::string_view o : opts)
        if (o.substr(0, prefix.size()) == prefix) out.emplace_back(o);
    return out;
}

void ConfigWrapper::deprecate(std::string_view option, std::optional<std::string> value) {
    if (!store_->has_option(section_, option)) return;
    std::string msg;
    if (!value) msg = "Option '" + q(option) + "' in section '" + section_ + "' is deprecated.";
    else msg = "Value '" + *value + "' in option '" + q(option) + "' in section '" + section_ + "' is deprecated.";
    if (dep_) dep_->deprecate(section_, std::string(option), std::move(value), std::move(msg));
}

Origin ConfigWrapper::where(std::string_view option) const {
    std::string o = ascii_lower(option);
    if (const SectionRec* s = store_->find(section_))
        for (const OptionRec& r : s->opts)
            if (store_->name_of(r) == o) return r.origin;
    for (const OptionRec& r : store_->defaults().opts)
        if (store_->name_of(r) == o) return r.origin;
    return Origin{};
}

}  // namespace ph::cfg
