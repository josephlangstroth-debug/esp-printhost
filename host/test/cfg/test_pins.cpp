// SPDX-License-Identifier: GPL-3.0-only
// PinResolver, PinSpace, board_pins, the [mcu] reads and the module runner against the oracle vectors and by hand.
#include "tests.h"
#include "testkit.h"
#include "result_json.h"

#include "ph/cfg/loader.h"
#include "ph/cfg/modules.h"
#include "ph/cfg/pins.h"
#include "ph/cfg/vfs.h"
#include "ph/cfg/wrapper.h"

#include <set>
#include <string>
#include <vector>

namespace cfgt {

using namespace ph::cfg;
using nlohmann::json;

namespace {

json params_json(const PinParams& p, bool with_share) {
    json j = {{"chip_name", p.chip_name}, {"pin", p.pin}, {"invert", p.invert}, {"pullup", p.pullup}};
    if (with_share) j["share_type"] = p.share_type ? json(*p.share_type) : json(nullptr);
    return j;
}

json state_json(PinSpace& ps) {
    json st = json::object();
    for (const std::string& n : ps.chip_names()) {
        json a = json::object(), r = json::object();
        for (const auto& kv : ps.get_pin_resolver(n).aliases()) a[kv.first] = kv.second;
        for (const auto& kv : ps.get_pin_resolver(n).reserved()) r[kv.first] = kv.second;
        st[n] = {{"aliases", a}, {"reserved", r}};
    }
    return st;
}

json run_op(PinSpace& ps, const json& o) {
    const std::string op = o["op"];
    try {
        json v = nullptr;
        if (op == "register_chip") {
            ps.register_chip(o["name"].get<std::string>(), ChipKind::Virtual);
        } else if (op == "alias") {
            ps.get_pin_resolver(o["chip"].get<std::string>()).alias_pin(o["alias"].get<std::string>(), o["pin"].get<std::string>());
        } else if (op == "reserve") {
            ps.get_pin_resolver(o["chip"].get<std::string>()).reserve_pin(o["pin"].get<std::string>(), o["name"].get<std::string>());
        } else if (op == "parse") {
            v = params_json(ps.parse_pin(o["desc"].get<std::string>(), o.value("invert", false), o.value("pullup", false)), false);
        } else if (op == "lookup") {
            std::optional<std::string> share;
            if (o.contains("share") && !o["share"].is_null()) share = o["share"].get<std::string>();
            v = params_json(ps.lookup_pin(o["desc"].get<std::string>(), o.value("invert", false), o.value("pullup", false), share), true);
        } else if (op == "setup") {
            v = params_json(ps.setup_pin(o["type"].get<std::string>(), o["desc"].get<std::string>()), true);
        } else if (op == "allow_multi") {
            ps.allow_multi_use_pin(o["desc"].get<std::string>());
        } else if (op == "reset") {
            PinParams p;
            p.chip_name = o["chip"].get<std::string>();
            p.pin = o["pin"].get<std::string>();
            ps.reset_pin_sharing(p);
        } else if (op == "claim") {
            v = ps.get_pin_resolver(o["chip"].get<std::string>()).claim(o["name"].get<std::string>());
        } else if (op == "update_command") {
            v = ps.get_pin_resolver(o["chip"].get<std::string>()).update_command(o["cmd"].get<std::string>());
        } else {
            CHECK(false);
        }
        return {{"ok", true}, {"value", v}};
    } catch (const PinError& e) {
        return {{"ok", false}, {"error", e.what()}};
    }
}

struct Fx {
    MemBackend mem;
    Vfs vfs;
    Loaded l;
    AccessTracker tr;
    PinSpace ps;
    Fx(const std::string& text, const std::vector<std::string>& chips) {
        vfs.mount("/v", &mem);
        mem.put("/printer.cfg", text);
        l = load_main_config(vfs, "/v/printer.cfg");
        for (const std::string& c : chips) ps.register_chip(c, ChipKind::Virtual);
    }
    ConfigWrapper w(const std::string& section) { return ConfigWrapper(*l.config, tr, section); }
    json tracker() const {
        json t = json::array();
        for (const auto& it : tr.items()) t.push_back(json::array({it.first.first, it.first.second, pyval_to_json(it.second)}));
        return t;
    }
};

// What the oracle does for a board_pins case: every section whose first word is board_pins, in order, stopping at the first error.
json run_board_pins(const std::string& cfg, const std::vector<std::string>& chips) {
    Fx fx(cfg, chips);
    CHECK(fx.l.report.loaded());
    ConfigWrapper base = fx.w("printer");
    json err = nullptr;
    try {
        for (const ConfigWrapper& s : base.get_prefix_sections("")) {
            if (py_first_word(s.get_name()) != "board_pins") continue;
            ConfigWrapper w = base.getsection(s.get_name());
            load_board_pins(w, fx.ps);
        }
    } catch (const ConfigError& e) {
        err = e.what();
    } catch (const PinError& e) {
        err = e.what();
    }
    return {{"ok", err.is_null()}, {"error", err}, {"state", state_json(fx.ps)}, {"tracker", fx.tracker()}};
}

template <class F>
std::string pin_err(F f) {
    try {
        f();
    } catch (const PinError& e) {
        return e.what();
    } catch (const ConfigError& e) {
        return e.what();
    }
    return "<no throw>";
}

std::string aliases_text(PinSpace& ps, const char* chip = "mcu") {
    std::string t;
    for (const auto& kv : ps.get_pin_resolver(chip).aliases()) t += kv.first + "=" + kv.second + ";";
    return t;
}

}  // namespace

void test_pins_vectors() {
    auto cases = read_jsonl(std::string(vector_dir()) + "/unit/pins.jsonl");
    CHECK(cases.size() >= 150);
    int bad = 0;
    for (const json& c : cases) {
        PinSpace ps;
        for (const json& n : c["chips"]) ps.register_chip(n.get<std::string>(), ChipKind::Virtual);
        json results = json::array();
        for (const json& o : c["ops"]) results.push_back(run_op(ps, o));
        json got = {{"results", results}, {"state", state_json(ps)}};
        if (got == c["expect"]) {
            CHECK(true);
            continue;
        }
        CHECK(false);
        if (++bad <= 10)
            std::printf("  case %s\n    expected %s\n    got      %s\n", c["id"].get<std::string>().c_str(), c["expect"].dump().c_str(), got.dump().c_str());
    }
}

void test_board_pins_vectors() {
    auto cases = read_jsonl(std::string(vector_dir()) + "/unit/board_pins.jsonl");
    CHECK(cases.size() >= 60);
    int bad = 0;
    for (const json& c : cases) {
        json got = run_board_pins(c["cfg"].get<std::string>(), c["chips"].get<std::vector<std::string>>());
        if (got == c["expect"]) {
            CHECK(true);
            continue;
        }
        CHECK(false);
        if (++bad <= 10)
            std::printf("  case %s\n    expected %s\n    got      %s\n", c["id"].get<std::string>().c_str(), c["expect"].dump().c_str(), got.dump().c_str());
    }
}

void test_pins_alias_null_is_ordinary() {
    PinSpace ps;
    ps.register_chip("mcu", ChipKind::UartMcu);
    PinResolver& r = ps.get_pin_resolver("mcu");
    r.alias_pin("x", "null");  // no error until something claims x
    CHECK(r.aliases().at("x") == "null");
    CHECK(r.claim("x") == "null");
}

void test_pins_alias_chain_back_propagation() {
    PinSpace ps;
    ps.register_chip("mcu", ChipKind::UartMcu);
    PinResolver& r = ps.get_pin_resolver("mcu");
    r.alias_pin("a", "b");
    r.alias_pin("b", "PA1");
    CHECK(aliases_text(ps) == "a=PA1;b=PA1;");
    PinSpace qs;
    qs.register_chip("mcu", ChipKind::UartMcu);
    qs.get_pin_resolver("mcu").alias_pin("b", "PA1");
    qs.get_pin_resolver("mcu").alias_pin("a", "b");
    CHECK(aliases_text(qs) == "a=PA1;b=PA1;");
    CHECK(pin_err([&] { r.alias_pin("a", "PA2"); }) == "Alias a mapped to PA1 - can't alias to PA2");
    CHECK(pin_err([&] { r.alias_pin("z", "!PA2"); }) == "Invalid pin alias '!PA2'\n");
}

void test_pins_invalid_description_modifier_order() {
    PinSpace ps;
    ps.register_chip("mcu", ChipKind::UartMcu);
    CHECK(pin_err([&] { ps.parse_pin("!^PA1", true, true); }) == "Invalid pin description '!^PA1'\nFormat is: [^~] [!] [chip_name:] pin_name");
    PinParams p = ps.parse_pin("^!PA1", true, true);
    CHECK(p.pullup == 1 && p.invert == 1 && p.pin == "PA1" && p.chip_name == "mcu");
    CHECK(pin_err([&] { ps.parse_pin("^PA1", true, false); }) == "Invalid pin description '^PA1'\nFormat is: [!] [chip_name:] pin_name");
    CHECK(ps.parse_pin("~PA1", false, true).pullup == -1);
    CHECK(pin_err([&] { ps.parse_pin("x:PA1"); }) == "Unknown pin chip name 'x'");
}

void test_pins_share_key_as_written() {
    PinSpace ps;
    ps.register_chip("mcu", ChipKind::UartMcu);
    ps.lookup_pin("PA1");
    CHECK(pin_err([&] { ps.lookup_pin("mcu:PA1"); }) == "pin PA1 used multiple times in config");
    // an alias name and the pin it names are different keys: aliases are not resolved by lookup_pin
    ps.get_pin_resolver("mcu").alias_pin("a", "PB1");
    ps.lookup_pin("a");
    ps.lookup_pin("PB1");
    CHECK(pin_err([&] { ps.lookup_pin("a"); }) == "pin a used multiple times in config");
    ps.lookup_pin("PC1", false, false, "s");
    CHECK(ps.lookup_pin("PC1", false, false, "s").share_type.value() == "s");
    CHECK(pin_err([&] { ps.lookup_pin("!PC1", true, false, "s"); }) == "Shared pin PC1 must have same polarity");
}

void test_board_pins_blank_and_comment_lines_in_aliases() {
    json hash = run_board_pins("[board_pins x]\naliases: a=PA1,\n\t# note\n\n\tb=PA2\n", {"mcu"});
    CHECK(hash["ok"] == true);
    CHECK(hash["state"]["mcu"]["aliases"] == json({{"a", "PA1"}, {"b", "PA2"}}));
    json semi = run_board_pins("[board_pins x]\naliases: a=PA1,\n\t; note\n\tb=PA2\n;only\n", {"mcu"});
    CHECK(semi["ok"] == true);
    CHECK(semi["state"]["mcu"]["aliases"] == json({{"a", "PA1"}, {"b", "PA2"}}));
}

void test_board_pins_reserve_with_angle_brackets() {
    Fx fx("[board_pins x]\naliases: PA1=<spi>, a=PA2, b=<open\n", {"mcu"});
    ConfigWrapper w = fx.w("board_pins x");
    load_board_pins(w, fx.ps);
    PinResolver& r = fx.ps.get_pin_resolver("mcu");
    CHECK(r.reserved().size() == 1 && r.reserved().at("PA1") == "<spi>");
    CHECK(aliases_text(fx.ps) == "a=PA2;b=<open;");
    CHECK(pin_err([&] { r.claim("PA1"); }) == "pin PA1 is reserved for <spi>");
}

void test_mcu_getter_order_and_registration() {
    Fx fx("[mcu rpi]\nserial: /tmp/klipper_host_mcu\n[mcu]\nserial: /dev/x\n[mcu z]\nserial: /dev/y\nbaud: 115200\nrestart_method: command\n", {});
    {
        ConfigWrapper w = fx.w("mcu rpi");
        load_mcu(w, fx.ps);
    }
    CHECK(fx.tr.items().size() == 2);
    CHECK(fx.tr.items()[0].first.first == "mcu rpi" && fx.tr.items()[0].first.second == "serial");
    CHECK(fx.tr.items()[1].first.first == "mcu rpi" && fx.tr.items()[1].first.second == "max_stepper_error");
    CHECK(fx.tr.items()[1].second.same_as(PyVal::real(0.000025)));
    CHECK(fx.ps.has_chip("rpi") && fx.ps.chip_kind("rpi") == ChipKind::Absent);
    {
        ConfigWrapper w = fx.w("mcu");
        load_mcu(w, fx.ps);
    }
    CHECK(fx.tr.items().size() == 5);
    CHECK(fx.tr.items()[2].first.second == "serial");
    CHECK(fx.tr.items()[3].first.second == "baud");
    CHECK(fx.tr.items()[3].second.same_as(PyVal::integer(250000)));
    CHECK(fx.tr.items()[4].first.second == "max_stepper_error");  // restart_method: its default is None, never recorded
    CHECK(fx.ps.chip_kind("mcu") == ChipKind::UartMcu);
    {
        ConfigWrapper w = fx.w("mcu z");
        load_mcu(w, fx.ps);
    }
    CHECK(fx.tr.items()[7].first.second == "restart_method");  // serial, baud, restart_method, max_stepper_error after the five
    CHECK(fx.tr.items()[6].first.second == "baud" && fx.tr.items()[6].second.same_as(PyVal::integer(115200)));
    CHECK(fx.tr.items()[7].second.same_as(PyVal::str("command")));  // the value of the choice's key, not the mapped result
    CHECK(fx.tr.items()[8].first.second == "max_stepper_error");
    CHECK(fx.ps.has_chip("z"));
    Fx bad("[mcu]\nserial: /dev/x\nrestart_method: foo\n", {});
    ConfigWrapper wb = bad.w("mcu");
    CHECK(pin_err([&] { load_mcu(wb, bad.ps); }) == "Choice 'foo' for option 'restart_method' in section 'mcu' is not a valid choice");
    CHECK(!bad.ps.has_chip("mcu"));  // the choice is read before the chip is registered
    Fx lowbaud("[mcu]\nserial: /dev/x\nbaud: 1200\n", {});
    ConfigWrapper wl = lowbaud.w("mcu");
    CHECK(pin_err([&] { load_mcu(wl, lowbaud.ps); }) == "Option 'baud' in section 'mcu' must have minimum of 2400");
    Fx nos("[mcu]\nbaud: 250000\n", {});
    ConfigWrapper wn = nos.w("mcu");
    CHECK(pin_err([&] { load_mcu(wn, nos.ps); }) == "Option 'serial' in section 'mcu' must be specified");
    Fx stepper("[mcu]\nserial: /dev/x\nmax_stepper_error: -1\n", {});
    ConfigWrapper ws = stepper.w("mcu");
    CHECK(pin_err([&] { load_mcu(ws, stepper.ps); }) == "Option 'max_stepper_error' in section 'mcu' must have minimum of 0.0");
    CHECK(stepper.ps.has_chip("mcu"));  // registered before max_stepper_error is read
}

void test_mcu_duplicate_chip_name() {
    Fx fx("[mcu]\nserial: /dev/x\n[mcu mcu]\nserial: /dev/y\n", {});
    LoadReport rep;
    std::set<std::string> objects;
    load_pin_objects(*fx.l.config, fx.tr, fx.ps, rep, objects);
    const Diag* first = rep.klipper_first();
    CHECK(first != nullptr);
    if (first) CHECK(first->klipper_text == "Duplicate chip name 'mcu'" && first->section == "mcu mcu");
    CHECK(objects == std::set<std::string>({"mcu"}));
}

void test_mcu_absent_chip_kinds() {
    Fx fx("[mcu]\nserial: /dev/serial/by-id/usb-x\n[mcu rpi]\nserial: /tmp/klipper_host_mcu\n[mcu rp]\nserial: /dev/rpmsg_pru30\n"
          "[mcu can]\ncanbus_uuid: 0123456789ab\n[mcu cani]\ncanbus_uuid: 0123456789ac\ncanbus_interface: can1\n",
          {});
    LoadReport rep;
    std::set<std::string> objects;
    load_pin_objects(*fx.l.config, fx.tr, fx.ps, rep, objects);
    CHECK(rep.loaded());
    CHECK(fx.ps.chip_kind("mcu") == ChipKind::UartMcu);
    CHECK(fx.ps.chip_kind("rpi") == ChipKind::Absent);
    CHECK(fx.ps.chip_kind("rp") == ChipKind::Absent);
    CHECK(fx.ps.chip_kind("can") == ChipKind::Absent);
    CHECK(fx.ps.chip_kind("cani") == ChipKind::Absent);
    CHECK((fx.ps.chip_names() == std::vector<std::string>{"mcu", "rpi", "rp", "can", "cani"}));
    bool saw_iface = false, saw_baud_can = false;
    for (const auto& it : fx.tr.items()) {
        if (it.first.first == "mcu cani" && it.first.second == "canbus_interface") saw_iface = true;
        if (it.first.first == "mcu can" && it.first.second == "baud") saw_baud_can = true;
    }
    CHECK(saw_iface && !saw_baud_can);
}

void test_module_runner_collects_pin_and_config_errors() {
    Fx fx("[mcu]\nserial: /dev/x\n[mcu rpi]\nbaud: 250000\n[board_pins x]\nmcu: nope\naliases: a=PA1\n[board_pins y]\naliases: b=PB1\n"
          "[board_pinsz]\naliases: q=^PA1\n",
          {});
    LoadReport rep;
    std::set<std::string> objects;
    load_pin_objects(*fx.l.config, fx.tr, fx.ps, rep, objects);
    CHECK(rep.diags.size() == 2);
    CHECK(!rep.loaded());
    if (rep.diags.size() == 2) {
        CHECK(rep.diags[0].code == "module.error" && rep.diags[0].section == "mcu rpi");
        CHECK(rep.diags[0].klipper_text == "Option 'serial' in section 'mcu rpi' must be specified" && rep.diags[0].klipper_first);
        CHECK(rep.diags[1].section == "board_pins x" && rep.diags[1].klipper_text == "Unknown chip name 'nope'" && !rep.diags[1].klipper_first);
    }
    CHECK(objects == std::set<std::string>({"mcu", "board_pins y"}));
    CHECK(aliases_text(fx.ps) == "b=PB1;");
    ModuleRunner runner{rep};
    int ran = 0;
    CHECK(runner.run("s", [&] { ++ran; }));
    CHECK(!runner.run("t", [] { throw PinError("boom"); }));
    CHECK(!runner.run("u", [] { throw ConfigError("bang"); }));
    CHECK(ran == 1 && rep.diags.size() == 4 && rep.diags[3].klipper_text == "bang");
}

}  // namespace cfgt
