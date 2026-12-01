// SPDX-License-Identifier: GPL-3.0-only
#include "ph/gcode_rt/status.h"

#include "ph/gcode_rt/py_value.h"

#include <memory>
#include <stdexcept>

namespace ph::gc {

void StatusRegistry::add(const std::string& object, StatusBuilder b) { exact_[object] = std::move(b); }

void StatusRegistry::add_prefix(const std::string& prefix, PrefixBuilder b) {
    prefixes_.emplace_back(prefix, std::move(b));
}

jinja::value StatusRegistry::get(const std::string& object, double eventtime) const {
    auto it = exact_.find(object);
    if (it != exact_.end()) {
        jinja::value v = it->second(eventtime);
        if (v) return v;
    }
    for (const auto& p : prefixes_) {
        if (object.compare(0, p.first.size(), p.first) != 0) continue;
        jinja::value v = p.second(object, eventtime);
        if (v) return v;
    }
    return jinja::value();
}

namespace {

// Python's str.strip() for the whitespace a status name can carry
std::string py_strip(const std::string& s) {
    auto ws = [](unsigned char c) { return c == ' ' || (c >= '\t' && c <= '\r') || (c >= 0x1c && c <= 0x1f); };
    size_t b = 0, e = s.size();
    while (b < e && ws(static_cast<unsigned char>(s[b]))) b++;
    while (e > b && ws(static_cast<unsigned char>(s[e - 1]))) e--;
    return s.substr(b, e - b);
}

class PrinterObject : public jinja::value_object_t {
public:
    PrinterObject(const StatusRegistry& reg, std::function<double()> now) : reg_(reg), now_(std::move(now)) {
        has_builtins = false;
    }

    // what a render did to its copy of an object (a list that contains itself) is not freed by reference counting
    ~PrinterObject() override {
        for (auto& kv : cache_) py_break_cycles(kv.second);
    }

    jinja::value find(const jinja::value& key) override {
        jinja::value* v = lookup(key);
        return v ? *v : jinja::mk_val<jinja::value_undefined>("printer_object");
    }
    bool has_key(const jinja::value& key) override { return lookup(key) != nullptr; }
    jinja::value& at(const jinja::value& key, jinja::value& default_val) override {
        jinja::value* v = lookup(key);
        return v ? *v : default_val;
    }
    jinja::value& at(const jinja::value& key) override {
        jinja::value* v = lookup(key);
        if (!v) throw std::runtime_error("KeyError: " + jinja::value_to_py_str(key));
        return *v;
    }
    const std::vector<std::pair<jinja::value, jinja::value>>& as_ordered_object() const override {
        throw std::runtime_error("TypeError: iterating over printer is not supported");
    }

private:
    // GetStatusWrapper.__getitem__: nullptr is Python's KeyError
    jinja::value* lookup(const jinja::value& key) {
        const std::string name = py_strip(jinja::value_to_py_str(key));
        auto it = cache_.find(name);
        if (it != cache_.end()) return &it->second;
        if (!have_time_) {
            eventtime_ = now_();
            have_time_ = true;
        }
        jinja::value tree = reg_.get(name, eventtime_);
        if (!tree) return nullptr;
        return &cache_.emplace(name, std::move(tree)).first->second;
    }

    const StatusRegistry& reg_;
    std::function<double()> now_;
    bool have_time_ = false;
    double eventtime_ = 0;
    std::map<std::string, jinja::value> cache_;
};

}  // namespace

jinja::value make_printer_object(const StatusRegistry& reg, std::function<double()> now) {
    return jinja::mk_val<PrinterObject>(reg, std::move(now));
}

}  // namespace ph::gc
