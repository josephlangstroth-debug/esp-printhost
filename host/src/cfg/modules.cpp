// SPDX-License-Identifier: GPL-3.0-only
#include "ph/cfg/modules.h"

#include "ph/cfg/pyrules.h"

#include <vector>

namespace ph::cfg {

namespace {

bool starts_with(const std::string& s, std::string_view p) { return s.compare(0, p.size(), p) == 0; }

}  // namespace

std::string py_first_word(std::string_view name) {
    size_t i = 0;
    auto space_at = [&](size_t at, size_t& n) {
        char32_t cp = 0;
        n = utf8_decode(name, at, cp);
        return n != 0 && is_py_space(cp);
    };
    size_t n = 0;
    while (i < name.size() && space_at(i, n)) i += n;
    size_t j = i;
    while (j < name.size() && !space_at(j, n)) j += n ? n : 1;
    return std::string(name.substr(i, j - i));
}

std::vector<std::string> py_split_words(std::string_view name) {
    std::vector<std::string> words;
    size_t i = 0;
    auto space_at = [&](size_t at, size_t& n) {
        char32_t cp = 0;
        n = utf8_decode(name, at, cp);
        return n != 0 && is_py_space(cp);
    };
    size_t n = 0;
    while (i < name.size()) {
        while (i < name.size() && space_at(i, n)) i += n;
        if (i >= name.size()) break;
        size_t j = i;
        while (j < name.size() && !space_at(j, n)) j += n ? n : 1;
        words.emplace_back(name.substr(i, j - i));
        i = j;
    }
    return words;
}

std::optional<std::string> section_module(std::string_view section, LoadReport& report) {
    std::string w = py_first_word(section);
    if (!w.empty()) return w;
    Diag d;
    d.sev = Sev::Error;
    d.code = "section.no-module-name";
    d.klipper_text = "list index out of range";
    d.text = d.klipper_text;
    d.section = std::string(section);
    report.add(std::move(d));
    return std::nullopt;
}

void load_board_pins(ConfigWrapper& config, PinSpace& pins) {
    PyVal mcu_names = config.getlist("mcu", PyVal::tuple({PyVal::str("mcu")}));
    std::vector<PinResolver*> resolvers;
    for (const PyVal& n : mcu_names.t) resolvers.push_back(&pins.get_pin_resolver(n.s));
    std::vector<std::string> options = {"aliases"};
    for (std::string& o : config.get_prefix_options("aliases_")) options.push_back(std::move(o));
    for (const std::string& opt : options) {
        PyVal aliases = config.getlists(opt, std::nullopt, {"=", ","}, 2, ElemKind::Str);
        for (const PyVal& pair : aliases.t) {
            const std::string& name = pair.t[0].s;
            const std::string& value = pair.t[1].s;
            if (!value.empty() && value.front() == '<' && value.back() == '>') {
                for (PinResolver* r : resolvers) r->reserve_pin(name, value);
            } else {
                for (PinResolver* r : resolvers) r->alias_pin(name, value);
            }
        }
    }
}

void load_mcu(ConfigWrapper& config, PinSpace& pins) {
    std::string name = config.get_name();
    if (starts_with(name, "mcu ")) name = name.substr(4);
    bool absent = false;
    bool baud_read = false;
    PyVal canbus_uuid = config.get("canbus_uuid", PyVal::none());
    if (canbus_uuid.kind != PyVal::Kind::None) {
        config.get("canbus_interface", PyVal::str("can0"));
        absent = true;
    } else {
        PyVal serial = config.get("serial");
        if (starts_with(serial.s, "/dev/rpmsg_") || starts_with(serial.s, "/tmp/klipper_host_")) {
            absent = true;
        } else {
            config.getint("baud", PyVal::integer(250000), PyNum::integer(2400));
            baud_read = true;
        }
    }
    if (baud_read) {
        std::vector<std::pair<PyVal, PyVal>> methods;
        for (const char* m : {"arduino", "cheetah", "command", "rpi_usb"}) methods.push_back({PyVal::str(m), PyVal::str(m)});
        methods.insert(methods.begin(), {PyVal::none(), PyVal::none()});
        config.getchoice("restart_method", methods, PyVal::none());
    }
    pins.register_chip(name, absent ? ChipKind::Absent : ChipKind::UartMcu);
    config.getfloat("max_stepper_error", PyVal::real(0.000025), PyNum::real(0.0));
}

void load_pin_objects(const ConfigStore& store, AccessTracker& tracker, PinSpace& pins, LoadReport& report, std::set<std::string>& objects) {
    ConfigWrapper base(store, tracker, "printer");
    ModuleRunner runner{report};
    auto section = [&](const std::string& name) { return base.getsection(name); };
    if (runner.run("mcu", [&] {
            ConfigWrapper w = section("mcu");
            load_mcu(w, pins);
        }))
        objects.insert("mcu");
    for (ConfigWrapper& s : base.get_prefix_sections("mcu ")) {
        const std::string name = s.get_name();
        if (runner.run(name, [&] { load_mcu(s, pins); })) objects.insert(name);
    }
    for (ConfigWrapper& s : base.get_prefix_sections("")) {
        const std::string name = s.get_name();
        if (objects.count(name)) continue;
        if (py_first_word(name) != "board_pins") continue;
        if (runner.run(name, [&] { load_board_pins(s, pins); })) objects.insert(name);
    }
}

}  // namespace ph::cfg
