// SPDX-License-Identifier: GPL-3.0-only
// Task P1.9: Dictionary from JSON text and decode_payload / format_text, unit prefix dict_.
#include "../kctest.h"
#include "../golden/skr2_dict.h"
#include <ph/kc/cmdenc.h>
#include <ph/kc/dictionary.h>
#include <nlohmann/json.hpp>
#include <cstdint>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

using namespace ph::kc;

namespace {

const Dictionary& skr2() {
    static Dictionary d;
    static bool ok = [] { std::string e; return d.load_json(testdata::kSkr2DictJson, &e); }();
    if (!ok) { g_fail++; printf("FAIL %s:%d  the SKR2 dictionary does not load\n", __FILE__, __LINE__); }
    return d;
}

std::vector<uint8_t> unhex(const std::string& s) {
    std::vector<uint8_t> v;
    for (size_t i = 0; i + 1 < s.size();) {
        if (s[i] == ' ') { i++; continue; }
        v.push_back(static_cast<uint8_t>(std::stoi(s.substr(i, 2), nullptr, 16)));
        i += 2;
    }
    return v;
}

// decode hex and return format_text, or "ERR: <message>"
std::string text_of(const Dictionary& d, const std::string& hex) {
    std::vector<uint8_t> b = unhex(hex);
    DecodedMsg m;
    std::string err;
    if (!decode_payload(d, b.data(), b.size(), m, &err)) return "ERR: " + err;
    return format_text(m);
}

bool decode_fails(const Dictionary& d, const std::string& hex, std::string* err_out = nullptr) {
    std::vector<uint8_t> b = unhex(hex);
    DecodedMsg m;
    std::string err;
    bool ok = decode_payload(d, b.data(), b.size(), m, &err);
    if (err_out) *err_out = err;
    return !ok && !err.empty();
}

}  // namespace

KC_TEST(dict_skr2_load_and_counts) {
    Dictionary d;
    std::string err;
    CHECK(d.load_json(testdata::kSkr2DictJson, &err));
    auto j = nlohmann::json::parse(testdata::kSkr2DictJson);
    // the two DefaultMessages (msgproto.py:9-12) are keys of the file already, not counted twice
    KC_CHECK_EQ(d.command_count(), j["commands"].size());
    KC_CHECK_EQ(d.response_count(), j["responses"].size());
    KC_CHECK_EQ(d.version(), std::string("v0.10.0-1357-g2817b348"));
    double f = 0;
    CHECK(d.config_num("CLOCK_FREQ", f));
    KC_CHECK_BITS_EQ(f, 168000000.0);
    CHECK(!d.config_num("NO_SUCH_CONSTANT", f));
}

KC_TEST(dict_ids_and_id_bytes) {
    const Dictionary& d = skr2();
    struct { const char* name; int id; } ids[] = {{"queue_step", 22}, {"set_next_step_dir", 21}, {"reset_step_clock", 20}, {"trsync_start", 29},
        {"trsync_set_timeout", 28}, {"config_stepper", 23}, {"allocate_oids", 8}, {"finalize_config", 6}, {"queue_digital_out", 15}, {"endstop_home", 25}};
    for (auto& c : ids) {
        const MsgDef* m = d.by_name(c.name);
        CHECK(m != nullptr);
        if (m) KC_CHECK_EQ(m->id, c.id);
    }
    const MsgDef* qs = d.by_name("queue_step");
    CHECK(qs != nullptr);
    if (qs) {
        CHECK(qs->id_bytes == std::vector<uint8_t>({0x16}));
        KC_CHECK_EQ(qs->format, std::string("queue_step oid=%c interval=%u count=%hu add=%hi"));
        KC_CHECK_EQ(qs->params.size(), size_t(4));
        CHECK(d.by_format("queue_step oid=%c interval=%u count=%hu add=%hi") == qs);
        CHECK(qs->kind == MsgDef::Kind::Command);
    }
    const MsgDef* ads = d.by_format("config_ads1220 oid=%c spi_oid=%c data_ready_pin=%u");   // a negative msgid: one VLQ byte 0x62
    CHECK(ads != nullptr);
    if (ads) {
        KC_CHECK_EQ(ads->id, -30);
        CHECK(ads->id_bytes == std::vector<uint8_t>({0x62}));
        CHECK(d.by_id(-30) == ads);
    }
    CHECK(d.by_name("no_such_message") == nullptr);
    CHECK(d.by_id(9999) == nullptr);
    CHECK(d.by_format("queue_step oid=%c") == nullptr);

    // every dictionary key maps back to its kind and id
    auto j = nlohmann::json::parse(testdata::kSkr2DictJson);
    struct { const char* section; MsgDef::Kind kind; } secs[] = {{"commands", MsgDef::Kind::Command}, {"responses", MsgDef::Kind::Response}, {"output", MsgDef::Kind::Output}};
    for (auto& s : secs) {
        if (!j.contains(s.section)) continue;
        for (auto it = j[s.section].begin(); it != j[s.section].end(); ++it) {
            const MsgDef* m = d.by_format(it.key());
            CHECK(m != nullptr);
            if (!m) continue;
            KC_CHECK_EQ(m->id, it.value().get<int>());
            CHECK(m->kind == s.kind);
            CHECK(d.by_id(m->id) == m);
        }
    }
    const MsgDef* ir = d.by_name("identify_response");   // the DefaultMessages are keys of the file and carry their file kinds
    CHECK(ir != nullptr);
    if (ir) { KC_CHECK_EQ(ir->id, 0); CHECK(ir->kind == MsgDef::Kind::Response); }
    const MsgDef* idm = d.by_name("identify");
    CHECK(idm != nullptr);
    if (idm) { KC_CHECK_EQ(idm->id, 1); CHECK(idm->kind == MsgDef::Kind::Command); }
}

KC_TEST(dict_enum_pin_ranges) {
    const Dictionary& d = skr2();
    struct { const char* key; int v; } pins[] = {{"PA0", 0}, {"PA15", 15}, {"PB0", 16}, {"PB5", 21}, {"PI15", 143}, {"ADC_TEMPERATURE", 254}};
    for (auto& c : pins) {
        int64_t v = -1;
        CHECK(d.enum_value("pin", c.key, v));
        KC_CHECK_EQ(v, int64_t(c.v));
    }
    int64_t v = 0;
    CHECK(!d.enum_value("pin", "PZ9", v));
    CHECK(!d.enum_value("pin", "PA16", v));   // the range [0,16] ends at PA15
    CHECK(!d.enum_value("no_such_enum", "PA0", v));
    std::string k;
    CHECK(d.enum_key("pin", 21, k));
    KC_CHECK_EQ(k, "PB5");
    CHECK(d.enum_key("pin", 9999, k));
    KC_CHECK_EQ(k, "?9999");
    CHECK(d.enum_key("pin", -4, k));
    KC_CHECK_EQ(k, "?-4");
    CHECK(!d.enum_key("no_such_enum", 1, k));
}

KC_TEST(dict_param_enum_binding) {
    const Dictionary& d = skr2();
    const MsgDef* m = d.by_name("config_stepper");
    CHECK(m != nullptr);
    if (!m) return;
    KC_CHECK_EQ(m->params.size(), size_t(5));
    KC_CHECK_EQ(m->params[0].name, "oid");           CHECK(m->params[0].type == PT::Byte);  KC_CHECK_EQ(m->params[0].enum_name, "");
    KC_CHECK_EQ(m->params[1].name, "step_pin");      CHECK(m->params[1].type == PT::Byte);  KC_CHECK_EQ(m->params[1].enum_name, "pin");
    KC_CHECK_EQ(m->params[2].name, "dir_pin");       KC_CHECK_EQ(m->params[2].enum_name, "pin");
    KC_CHECK_EQ(m->params[3].name, "invert_step");   CHECK(m->params[3].type == PT::Byte);  KC_CHECK_EQ(m->params[3].enum_name, "");
    KC_CHECK_EQ(m->params[4].name, "step_pulse_ticks"); CHECK(m->params[4].type == PT::U32); KC_CHECK_EQ(m->params[4].enum_name, "");
    const MsgDef* qs = d.by_name("queue_step");
    CHECK(qs != nullptr);
    if (qs) { CHECK(qs->params[1].type == PT::U32); CHECK(qs->params[2].type == PT::U16); CHECK(qs->params[3].type == PT::I16); }
    const MsgDef* ir = d.by_name("identify_response");
    CHECK(ir != nullptr);
    if (ir) { CHECK(ir->params[1].type == PT::ProgmemBuf); }
}

KC_TEST(dict_rejects_bad_json) {
    Dictionary d;
    std::string err;
    CHECK(!d.load_json("{\"commands\":", &err));
    CHECK(!err.empty());
    err.clear();
    CHECK(!d.load_json("[]", &err));
    CHECK(!err.empty());
    err.clear();
    CHECK(!d.load_json("{\"commands\":{},\"responses\":[]}", &err));
    CHECK(!err.empty());
    err.clear();
    CHECK(!d.load_json("{\"commands\":{\"foo oid=%q\":2},\"responses\":{}}", &err));   // %q is no message type
    CHECK(!err.empty());
    CHECK(d.by_name("foo") == nullptr);
    err.clear();
    // msgproto.py lookup_output_params rescans from the second '%' of "%%" and finds no type there: Klipper's own identify fails on it too
    CHECK(!d.load_json("{\"commands\":{},\"responses\":{},\"output\":{\"at 5%% now\":3}}", &err));
    CHECK(!err.empty());
    // a failed load leaves the dictionary empty, and a good load replaces it
    CHECK(d.load_json(testdata::kSkr2DictJson, &err));
    CHECK(d.by_name("queue_step") != nullptr);
    CHECK(!d.load_json("{", &err));
    CHECK(d.by_name("queue_step") == nullptr);
    KC_CHECK_EQ(d.command_count(), size_t(0));
}

KC_TEST(dict_decode_masks_and_formats) {
    const Dictionary& d = skr2();
    KC_CHECK_EQ(text_of(d, "1c079ac6df877f"), "trsync_set_timeout oid=7 clock=2832712703");   // the 32-bit mask of PT_uint32.parse
    KC_CHECK_EQ(text_of(d, "160380e0390400"), "queue_step oid=3 interval=12345 count=4 add=0");
    KC_CHECK_EQ(text_of(d, "0800"), "allocate_oids count=0");
    KC_CHECK_EQ(text_of(d, "00 00 02 6162"), "identify_response offset=0 data=b'ab'");
    KC_CHECK_EQ(text_of(d, "00 00 03 0027ff"), "identify_response offset=0 data=b\"\\x00'\\xff\"");   // Python bytes repr
    KC_CHECK_EQ(text_of(d, "00 00 00"), "identify_response offset=0 data=b''");
    KC_CHECK_EQ(text_of(d, "00 00 06 5c0a0d09 2227"), "identify_response offset=0 data=b'\\\\\\n\\r\\t\"\\''");   // \ LF CR TAB " ' : both quotes, so ' is escaped
    KC_CHECK_EQ(text_of(d, "00 00 02 7f80"), "identify_response offset=0 data=b'\\x7f\\x80'");
    // enumerated parameters print their key; %c is an unsigned PT, so byte 7f decodes to 4294967295, not -1
    KC_CHECK_EQ(text_of(d, "170115147f00"), "config_stepper oid=1 step_pin=PB5 dir_pin=PB4 invert_step=4294967295 step_pulse_ticks=0");
    KC_CHECK_EQ(text_of(d, "1701ce0f147f00"), "config_stepper oid=1 step_pin=?9999 dir_pin=PB4 invert_step=4294967295 step_pulse_ticks=0");
    // only %i and %hi print signed: add=-1 (queue_step %hi, byte 7f), and the unsigned count of the same message stays masked
    KC_CHECK_EQ(text_of(d, "16 03 01 ff7f 7f"), "queue_step oid=3 interval=1 count=4294967295 add=-1");   // ff7f is -1 in the VLQ: masked for the unsigned %hu, signed for %hi
}

KC_TEST(dict_decode_errors) {
    const Dictionary& d = skr2();
    std::string err;
    CHECK(decode_fails(d, "", &err));                  CHECK(err.find("message id") != std::string::npos);
    CHECK(decode_fails(d, "ff", &err));                // a continuation byte with nothing after it
    CHECK(decode_fails(d, "80 64", &err));             // msgid 100: not in the dictionary
    CHECK(err.find("unknown message id 100") != std::string::npos);
    CHECK(decode_fails(d, "1c079ac6df87", &err));      // the last VLQ of trsync_set_timeout is cut
    CHECK(decode_fails(d, "1c07"));                    // a whole parameter is missing
    CHECK(decode_fails(d, "16"));                      // no parameters at all
    CHECK(decode_fails(d, "00 00 05 6162"));           // the string says 5 bytes, 2 follow
    CHECK(decode_fails(d, "00 00"));                   // the string length byte is missing
    CHECK(decode_fails(d, "080000", &err));            // a byte too many: msgproto.py "Extra data at end of message"
    CHECK(err.find("extra data") != std::string::npos);
    DecodedMsg m;
    m.def = d.by_name("allocate_oids");
    KC_CHECK_EQ(format_text(m), "allocate_oids");
}

// A dictionary that exercises what the SKR2 one has no instance of: an output section, ranges with a digit root, a missing default pair.
KC_TEST(dict_synthetic_output_ranges_and_defaults) {
    Dictionary d;
    std::string err;
    CHECK(d.load_json(R"({"commands":{"setup oid=%c bus=%u gp_pin=%u":2},"responses":{"reply n=%i":4},"output":{"mcu: x=%u s=%.*s":3},
        "enumerations":{"pin":{"PA0":[0,3],"X":9},"bus":{"R7":[10,3]}},"config":{"A":12,"B":"2.5","C":"PA3","D":""},"version":"v1"})", &err));
    KC_CHECK_EQ(d.command_count(), size_t(1));
    KC_CHECK_EQ(d.response_count(), size_t(1));
    KC_CHECK_EQ(d.version(), "v1");
    const MsgDef* id0 = d.by_id(0);   // DefaultMessages, absent from this file: responses
    CHECK(id0 != nullptr);
    if (id0) { KC_CHECK_EQ(id0->name, "identify_response"); CHECK(id0->kind == MsgDef::Kind::Response); }
    const MsgDef* id1 = d.by_id(1);
    CHECK(id1 != nullptr);
    if (id1) { CHECK(id1->kind == MsgDef::Kind::Response); }
    int64_t v = 0;
    CHECK(d.enum_value("pin", "PA2", v)); KC_CHECK_EQ(v, int64_t(2));
    CHECK(!d.enum_value("pin", "PA3", v));
    CHECK(d.enum_value("bus", "R7", v)); KC_CHECK_EQ(v, int64_t(10));
    CHECK(d.enum_value("bus", "R9", v)); KC_CHECK_EQ(v, int64_t(12));
    CHECK(!d.enum_value("bus", "R10", v));
    CHECK(d.enum_value("pin", "X", v)); KC_CHECK_EQ(v, int64_t(9));
    double f = 0;
    CHECK(d.config_num("A", f)); KC_CHECK_BITS_EQ(f, 12.0);
    CHECK(d.config_num("B", f)); KC_CHECK_BITS_EQ(f, 2.5);
    CHECK(!d.config_num("C", f));
    CHECK(!d.config_num("D", f));
    const MsgDef* setup = d.by_name("setup");
    CHECK(setup != nullptr);
    if (setup) { KC_CHECK_EQ(setup->params[1].enum_name, "bus"); KC_CHECK_EQ(setup->params[2].enum_name, "pin"); }   // name == enum, and the "_pin" suffix
    KC_CHECK_EQ(text_of(d, "02 01 0b 02"), "setup oid=1 bus=R8 gp_pin=PA2");
    KC_CHECK_EQ(text_of(d, "02 01 0f 02"), "setup oid=1 bus=?15 gp_pin=PA2");   // a value without a key
    KC_CHECK_EQ(text_of(d, "04 7f"), "reply n=-1");
    const MsgDef* out = d.by_id(3);
    CHECK(out != nullptr);
    if (out) { CHECK(out->kind == MsgDef::Kind::Output); CHECK(d.by_name("mcu:") == nullptr); KC_CHECK_EQ(out->params.size(), size_t(2)); }
    KC_CHECK_EQ(text_of(d, "03 05 02 6162"), "#output mcu: x=5 s=b'ab'");
    CHECK(decode_fails(d, "03 05"));
}

// The places where msgproto.py depends on JSON file order are resolved by sorted key order (dictionary.h): the SKR2 dictionary must not depend on it.
KC_TEST(dict_order_independent) {
    auto j = nlohmann::json::parse(testdata::kSkr2DictJson);
    std::vector<std::string> enum_names;
    for (auto it = j["enumerations"].begin(); it != j["enumerations"].end(); ++it) {
        enum_names.push_back(it.key());
        // no two keys of one enumeration share a value (reverse_enums keeps the last)
        std::vector<int64_t> seen;
        for (auto kv = it.value().begin(); kv != it.value().end(); ++kv) {
            int64_t start = kv.value().is_array() ? kv.value()[0].get<int64_t>() : kv.value().get<int64_t>();
            int64_t count = kv.value().is_array() ? kv.value()[1].get<int64_t>() : 1;
            for (int64_t i = 0; i < count; i++) {
                bool dup = false;
                for (int64_t s : seen) if (s == start + i) dup = true;
                CHECK(!dup);
                seen.push_back(start + i);
            }
        }
    }
    auto matches = [](const std::string& param, const std::string& e) {
        return param == e || (param.size() > e.size() && param.compare(param.size() - e.size() - 1, e.size() + 1, "_" + e) == 0);
    };
    std::vector<std::string> names;
    for (auto it = j["commands"].begin(); it != j["commands"].end(); ++it) names.push_back(it.key());
    for (auto it = j["responses"].begin(); it != j["responses"].end(); ++it) names.push_back(it.key());
    std::vector<std::string> msgnames;
    for (const std::string& fmt : names) {
        size_t sp = fmt.find(' ');
        std::string name = fmt.substr(0, sp);
        for (const auto& seen : msgnames) CHECK(seen != name);   // message names are unique across commands and responses
        msgnames.push_back(name);
        for (size_t pos = sp; pos != std::string::npos && pos < fmt.size();) {
            size_t start = pos + 1, end = fmt.find(' ', start);
            std::string arg = fmt.substr(start, end == std::string::npos ? std::string::npos : end - start);
            std::string pname = arg.substr(0, arg.find('='));
            int n = 0;
            for (const auto& e : enum_names) if (matches(pname, e)) n++;
            CHECK(n <= 1);   // no parameter matches two enumerations
            pos = end;
        }
    }
}

// The pointer maps of a Dictionary point into its own defs_ deque, so a copy would dangle: copying is deleted. Moving keeps the deque
// nodes (the standard guarantees that references into a moved container refer into the new one), so the defaulted moves are safe.
static_assert(!std::is_copy_constructible_v<Dictionary>, "Dictionary must not be copy constructible");
static_assert(!std::is_copy_assignable_v<Dictionary>, "Dictionary must not be copy assignable");
static_assert(std::is_move_constructible_v<Dictionary>, "Dictionary is movable");
static_assert(std::is_move_assignable_v<Dictionary>, "Dictionary is movable");

KC_TEST(dict_move_keeps_pointers) {
    const MsgDef* qs = nullptr;
    Dictionary b;
    {
        Dictionary a;
        std::string e;
        CHECK(a.load_json(testdata::kSkr2DictJson, &e));
        qs = a.by_name("queue_step");
        CHECK(qs != nullptr);
        Dictionary c(std::move(a));                // move construction: the nodes move with the deque
        CHECK(c.by_name("queue_step") == qs);
        b = std::move(c);                          // move assignment
    }                                              // a and c are gone; qs lives in b
    CHECK(b.by_name("queue_step") == qs);
    if (qs) {
        KC_CHECK_EQ(qs->name, std::string("queue_step"));
        KC_CHECK_EQ(qs->id, 22);
        CHECK(b.by_id(22) == qs);
        CHECK(b.by_format(qs->format) == qs);
    }
}
