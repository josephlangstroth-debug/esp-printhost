// SPDX-License-Identifier: GPL-3.0-only
#include "effects.h"

#include <cctype>
#include <fstream>
#include <map>
#include <stdexcept>

namespace ph::gc::testkit {

namespace {

const char* const kWaitNames[] = {"None",      "MovesIdle", "Homing",   "Heater",  "TempRange",
                                  "ProbeRun", "IdleThenMotorsOff", "Throttle", "Until"};

Wait::Kind wait_kind(const std::string& name) {
    for (size_t i = 0; i < sizeof(kWaitNames) / sizeof(kWaitNames[0]); i++)
        if (name == kWaitNames[i]) return static_cast<Wait::Kind>(i);
    throw std::runtime_error("effects: unknown wait kind '" + name + "'");
}

void validate_ops(const std::string& name, const json& ops) {
    static const char* const kOps[] = {"set", "set_param", "home", "move", "save_state",
                                       "restore_state", "fail", "wait", "script"};
    if (!ops.is_array()) throw std::runtime_error("effects: " + name + ": ops must be an array");
    for (size_t i = 0; i < ops.size(); i++) {
        const json& op = ops[i];
        std::string kind = op.is_object() && op.contains("op") && op["op"].is_string() ? op["op"].get<std::string>() : "";
        bool known = false;
        for (const char* k : kOps) known = known || kind == k;
        if (!known) throw std::runtime_error("effects: " + name + " op " + std::to_string(i) + ": unknown op '" + kind + "'");
        if (kind == "wait") wait_kind(op.value("kind", ""));
        if (kind == "script" && i + 1 != ops.size())
            throw std::runtime_error("effects: " + name + ": a script op must be the last op");
    }
}

std::vector<std::string> split_path(const std::string& path) {
    std::vector<std::string> keys;
    size_t pos = 0;
    while (true) {
        size_t slash = path.find('/', pos);
        if (slash == std::string::npos) {
            keys.push_back(path.substr(pos));
            break;
        }
        keys.push_back(path.substr(pos, slash - pos));
        pos = slash + 1;
    }
    return keys;
}

const json& get_path(const json& status, const std::string& path) {
    const json* node = &status;
    for (const std::string& k : split_path(path)) node = &node->at(k);
    return *node;
}

void set_path(json& status, const std::string& path, const json& value) {
    std::vector<std::string> keys = split_path(path);
    json* node = &status;
    for (size_t i = 0; i + 1 < keys.size(); i++) {
        json& nxt = (*node)[keys[i]];
        if (!nxt.is_object()) nxt = json::object();
        node = &nxt;
    }
    (*node)[keys.back()] = value;
}

bool truthy(const json& j) {
    if (j.is_boolean()) return j.get<bool>();
    if (j.is_number()) return j.get<double>() != 0.0;
    if (j.is_null()) return false;
    return !j.empty();
}

void put(EffectsState& st, const std::string& path, const json& value, json& fx) {
    set_path(st.status, path, value);
    fx[path] = value;
}

// '{P}' in a path is the parameter P as written; false (skip the op) when P is absent
bool substitute(const std::string& path, const GCodeCommand& g, std::string& out) {
    out.clear();
    size_t i = 0;
    while (i < path.size()) {
        if (path[i] == '{') {
            size_t j = i + 1;
            while (j < path.size() && (std::isalnum(static_cast<unsigned char>(path[j])) || path[j] == '_')) j++;
            if (j > i + 1 && j < path.size() && path[j] == '}') {
                const std::string* v = g.params().find(path.substr(i + 1, j - i - 1));
                if (!v) return false;
                out += *v;
                i = j + 1;
                continue;
            }
        }
        out += path[i++];
    }
    return true;
}

const char* const kAxes = "xyz";

void flatten(const json& j, const std::string& prefix, std::map<std::string, json>& out) {
    bool tag = j.is_object() && j.size() == 1 && j.contains("__tuple__");
    if (j.is_object() && !j.empty() && !tag) {
        for (auto it = j.begin(); it != j.end(); ++it) flatten(it.value(), prefix.empty() ? it.key() : prefix + "/" + it.key(), out);
    } else {
        out[prefix] = j;
    }
}

// Python's == on JSON values: numbers by value, not by kind
bool py_equal(const json& a, const json& b) {
    if (a.is_number() && b.is_number()) return a.get<double>() == b.get<double>();
    if (a.is_boolean() != b.is_boolean() && (a.is_number() || b.is_number())) {
        const json& n = a.is_number() ? a : b;
        const json& t = a.is_boolean() ? a : b;
        return n.get<double>() == (t.get<bool>() ? 1.0 : 0.0);
    }
    return a == b;
}

}  // namespace

EffectsTable EffectsTable::load(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("effects: cannot open " + path);
    json data = json::parse(f);
    if (!data.contains("version") || data["version"] != 1) throw std::runtime_error("effects.json: unsupported version");
    EffectsTable t;
    t.constants = data.at("constants");
    t.add_extra(data.at("commands"));
    return t;
}

bool EffectsTable::has(const std::string& cmd) const { return commands.contains(cmd); }

const json* EffectsTable::ops(const std::string& cmd) const {
    auto it = commands.find(cmd);
    return it == commands.end() ? nullptr : &it.value();
}

std::vector<std::string> EffectsTable::names() const {
    std::vector<std::string> out;
    for (auto it = commands.begin(); it != commands.end(); ++it) out.push_back(it.key());
    return out;
}

void EffectsTable::add_extra(const json& extra) {
    for (auto it = extra.begin(); it != extra.end(); ++it) validate_ops(it.key(), it.value());
    for (auto it = extra.begin(); it != extra.end(); ++it) commands[it.key()] = it.value();
}

EffectsState EffectsState::from_ctx(const json& ctx_printer) {
    EffectsState s;
    s.status = ctx_printer;
    return s;
}

EffectResult apply_effects(const EffectsTable& table, EffectsState& st, GCodeCommand& g) {
    EffectResult r;
    const json* ops = table.ops(g.command());
    if (!ops) return r;
    for (const json& op : *ops) {
        const std::string kind = op.at("op").get<std::string>();
        if (kind == "wait") {
            r.wait = wait_kind(op.at("kind").get<std::string>());
            continue;
        }
        if (kind == "script") {
            r.script = op.at("text").get<std::string>();
            r.script_catch = op.value("catch", false);
            continue;
        }
        std::string path;
        if (op.contains("path") && !substitute(op["path"].get<std::string>(), g, path)) continue;

        if (kind == "set") {
            put(st, path, op.at("value"), r.fx);
        } else if (kind == "set_param") {
            const std::string param = op.at("param").get<std::string>();
            const bool has_default = op.contains("default");
            const std::string* raw = g.params().find(param);
            if (!raw && !has_default) continue;
            const std::string as = op.value("as", "float");
            json value;
            if (as == "float") value = raw ? json(g.get_float(param)) : op["default"];
            else if (as == "int") value = raw ? json(g.get_int(param)) : op["default"];
            else if (as == "str") value = raw ? json(g.get(param)) : op["default"];
            else throw std::runtime_error("effects: set_param: unknown \"as\" '" + as + "'");
            if (op.contains("div")) value = value.get<double>() / op["div"].get<double>();
            put(st, path, value, r.fx);
        } else if (kind == "home") {
            std::string axes;
            for (const char* a = kAxes; *a; a++)
                if (g.params().find(std::string(1, static_cast<char>(std::toupper(*a))))) axes += *a;
            if (axes.empty()) axes = kAxes;
            const std::string homed = get_path(st.status, "toolhead/homed_axes").get<std::string>();
            std::string uni;
            for (const char* a = kAxes; *a; a++)
                if (homed.find(*a) != std::string::npos || axes.find(*a) != std::string::npos) uni += *a;
            put(st, "toolhead/homed_axes", uni, r.fx);
            for (char a : axes) {
                const json& home = table.constants.at("home_position").at(std::string(1, a));
                put(st, std::string("toolhead/position/") + a, home, r.fx);
                put(st, std::string("gcode_move/gcode_position/") + a, home, r.fx);
            }
        } else if (kind == "move") {
            for (char a : std::string("xyze")) {
                const std::string key(1, static_cast<char>(std::toupper(a)));
                if (!g.params().find(key)) continue;
                double value = g.get_float(key);
                bool absolute = truthy(get_path(st.status, a == 'e' ? "gcode_move/absolute_extrude"
                                                                    : "gcode_move/absolute_coordinates"));
                if (!absolute) value = get_path(st.status, std::string("gcode_move/gcode_position/") + a).get<double>() + value;
                put(st, std::string("toolhead/position/") + a, value, r.fx);
                put(st, std::string("gcode_move/gcode_position/") + a, value, r.fx);
            }
        } else if (kind == "save_state") {
            const std::string* nm = g.params().find("NAME");
            json saved = json::object();
            saved["absolute_coordinates"] = get_path(st.status, "gcode_move/absolute_coordinates");
            saved["absolute_extrude"] = get_path(st.status, "gcode_move/absolute_extrude");
            saved["gcode_position"] = get_path(st.status, "gcode_move/gcode_position");
            saved["position"] = get_path(st.status, "toolhead/position");
            st.saved[nm ? *nm : "default"] = saved;
        } else if (kind == "restore_state") {
            const std::string* nm = g.params().find("NAME");
            const std::string name = nm ? *nm : "default";
            auto it = st.saved.find(name);
            if (it == st.saved.end()) throw CommandError("Unknown g-code state: " + name);
            const json saved = it->second;
            put(st, "gcode_move/absolute_coordinates", saved.at("absolute_coordinates"), r.fx);
            put(st, "gcode_move/absolute_extrude", saved.at("absolute_extrude"), r.fx);
            for (char a : std::string("xyze"))
                put(st, std::string("gcode_move/gcode_position/") + a, saved.at("gcode_position").at(std::string(1, a)), r.fx);
            for (char a : std::string("xyze"))
                put(st, std::string("toolhead/position/") + a, saved.at("position").at(std::string(1, a)), r.fx);
        } else if (kind == "fail") {
            throw CommandError(op.at("message").get<std::string>());
        }
    }
    return r;
}

json status_diff(const json& before, const json& after) {
    std::map<std::string, json> b, a;
    flatten(before, "", b);
    flatten(after, "", a);
    json out = json::object();
    for (const auto& kv : a) {
        auto it = b.find(kv.first);
        if (it == b.end() || !py_equal(it->second, kv.second)) out[kv.first] = kv.second;
    }
    return out;
}

}  // namespace ph::gc::testkit
