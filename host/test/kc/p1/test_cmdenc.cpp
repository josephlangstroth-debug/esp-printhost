// SPDX-License-Identifier: GPL-3.0-only
// Task P1.10: CommandEncoder (MessageParser.create_command / lookup_command, MessageFormat.encode / encode_by_name), unit prefix cmdenc_.
// Every expected byte string below was made by Klipper's own msgproto.py; cmd_encode.jsonl (written by gen_vectors.py --section cmd) holds
// the same kind of line in bulk.
#include "../kctest.h"
#include "../kctest_json.h"
#include "../golden/skr2_dict.h"
#include <ph/kc/cmdenc.h>
#include <ph/kc/dictionary.h>
#include <nlohmann/json.hpp>
#include <cstdint>
#include <set>
#include <string>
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

std::string hexs(const std::vector<uint8_t>& v) {
    static const char d[] = "0123456789abcdef";
    std::string s;
    for (uint8_t b : v) { s += d[b >> 4]; s += d[b & 15]; }
    return s;
}

// create_command text -> hex of the output, or "ERR: <message>"
std::string made(const std::string& text) {
    CommandEncoder e(skr2());
    std::vector<uint8_t> out;
    std::string err;
    if (!e.create_command(text, out, &err)) return "ERR: " + err + (out.empty() ? "" : " (output not empty)");
    return hexs(out);
}

std::string made_with_count(const std::string& literal) { return made("allocate_oids count=" + literal); }

using Named = std::vector<std::pair<std::string, CmdValue>>;

}  // namespace

KC_TEST(cmdenc_create_known) {
    struct { const char* text; const char* hex; } c[] = {
        {"allocate_oids count=29", "081d"},
        {"allocate_oids count=0", "0800"},
        {"allocate_oids count=0x1d", "081d"},
        {"finalize_config crc=3912464276", "068ec9cdef14"},
        {"finalize_config crc=942140474", "0683c19fd83a"},
        {"trsync_set_timeout oid=7 clock=7127679999", "1c079ac6df877f"},
        {"queue_step oid=3 interval=12345 count=4 add=0", "160380e0390400"},
        {"config_stepper oid=1 step_pin=PB5 dir_pin=PB4 invert_step=-1 step_pulse_ticks=0", "170115147f00"},
    };
    for (auto& k : c) KC_CHECK_EQ(made(k.text), std::string(k.hex));
}

KC_TEST(cmdenc_positional_64bit) {
    CommandEncoder e(skr2());
    std::string err;
    const MsgDef* m = e.lookup_command("trsync_start oid=%c report_clock=%u report_ticks=%u expire_reason=%c", &err);
    CHECK(m != nullptr);
    if (!m) return;
    CHECK(m == skr2().by_name("trsync_start"));
    std::vector<uint8_t> out;
    CHECK(e.encode(*m, {CmdValue::Int(7), CmdValue::Int(7085679999LL), CmdValue::Int(12600000), CmdValue::Int(4)}, out, &err));
    KC_CHECK_EQ(hexs(out), std::string("1d079ab2dbca7f8681854004"));
}

KC_TEST(cmdenc_by_name) {
    CommandEncoder e(skr2());
    std::vector<uint8_t> out;
    std::string err;
    CHECK(e.encode_by_name("queue_step", {{"oid", CmdValue::Int(3)}, {"interval", CmdValue::Int(12345)}, {"count", CmdValue::Int(4)}, {"add", CmdValue::Int(0)}}, out, &err));
    KC_CHECK_EQ(hexs(out), std::string("160380e0390400"));
    // the order of the named list does not matter; an enumerated parameter takes its key
    CHECK(e.encode_by_name("config_stepper", {{"step_pulse_ticks", CmdValue::Int(0)}, {"invert_step", CmdValue::Int(-1)}, {"dir_pin", CmdValue::Str("PB4")},
                                              {"step_pin", CmdValue::Str("PB5")}, {"oid", CmdValue::Int(1)}}, out, &err));
    KC_CHECK_EQ(hexs(out), std::string("170115147f00"));
}

KC_TEST(cmdenc_errors) {
    CommandEncoder e(skr2());
    std::string err;
    CHECK(e.lookup_command("nosuch oid=%c", &err) == nullptr);
    KC_CHECK_EQ(err, std::string("Unknown command: nosuch"));
    CHECK(e.lookup_command("queue_step oid=%c", &err) == nullptr);
    KC_CHECK_EQ(err, std::string("Command format mismatch: queue_step oid=%c vs queue_step oid=%c interval=%u count=%hu add=%hi"));
    // msgproto.py compares the text as given (only the name is taken from the stripped text)
    CHECK(e.lookup_command(" allocate_oids count=%c", &err) == nullptr);
    KC_CHECK_EQ(err, std::string("Command format mismatch:  allocate_oids count=%c vs allocate_oids count=%c"));
    CHECK(e.lookup_command("allocate_oids count=%c", &err) == skr2().by_name("allocate_oids"));

    KC_CHECK_EQ(made("nosuch oid=1"), std::string("ERR: Unknown command: nosuch"));
    KC_CHECK_EQ(made("queue_step oid=abc"), std::string("ERR: Unable to extract params from: queue_step"));
    KC_CHECK_EQ(made("queue_step foo=1"), std::string("ERR: Unable to extract params from: queue_step"));
    KC_CHECK_EQ(made("queue_step oid"), std::string("ERR: Unable to extract params from: queue_step"));          // no '=': dict() of a one-element list
    KC_CHECK_EQ(made("queue_step =1"), std::string("ERR: Unable to extract params from: queue_step"));
    KC_CHECK_EQ(made("queue_step oid=1"), std::string("ERR: Unable to encode: queue_step"));                     // parameters missing
    KC_CHECK_EQ(made("config_stepper oid=1 step_pin=PZ9 dir_pin=PB4 invert_step=0 step_pulse_ticks=0"), std::string("ERR: Unknown value 'PZ9' in enumeration 'pin'"));
    // extraction fails before encoding is tried: the unknown pin is not reported when another argument is bad
    KC_CHECK_EQ(made("config_stepper oid=1 step_pin=PZ9 dir_pin=PB4 invert_step=x step_pulse_ticks=0"), std::string("ERR: Unable to extract params from: config_stepper"));
    // the empty text, and one of whitespace only, encode to nothing and succeed
    CommandEncoder e2(skr2());
    std::vector<uint8_t> out = {1, 2, 3};
    CHECK(e2.create_command("", out, &err));
    CHECK(out.empty());
    out = {1, 2, 3};
    CHECK(e2.create_command(" \t ", out, &err));
    CHECK(out.empty());
    // err may be null
    CHECK(!e2.create_command("nosuch", out, nullptr));
    CHECK(e2.lookup_command("nosuch", nullptr) == nullptr);
}

KC_TEST(cmdenc_buffer_param) {
    const std::string head = "config_spi_shutdown oid=2 spi_oid=1 shutdown_msg=";
    KC_CHECK_EQ(made(head + "0a0b"), std::string("210201020a0b"));   // a length byte, then the bytes
    // msgproto.py:299-307: the text is one integer, written as len(text)//2 bytes
    KC_CHECK_EQ(made(head + "abc"), std::string("21020101bc"));       // three digits: one byte, the low one
    KC_CHECK_EQ(made(head), std::string("21020100"));                 // empty text: no bytes
    KC_CHECK_EQ(made(head + "0x1f"), std::string("210201" "02001f"));   // the prefix counts in the length: two bytes
    KC_CHECK_EQ(made(head + "0X1F"), std::string("210201" "02001f"));
    KC_CHECK_EQ(made(head + "0a_0b"), std::string("210201020a0b"));  // an underscore between digits is read and counts in the length (5//2 = 2)
    KC_CHECK_EQ(made(head + "-1f"), std::string("210201" "01e1"));    // negative: two's complement of -31 in one byte
    KC_CHECK_EQ(made(head + "-0001"), std::string("210201" "02ffff"));
    KC_CHECK_EQ(made(head + "1"), std::string("21020100"));           // one digit: no bytes
    // wider than 64 bits: 20 bytes
    KC_CHECK_EQ(made(head + "00112233445566778899aabbccddeeff01020304"), std::string("210201" "14" "00112233445566778899aabbccddeeff01020304"));
    // digits beyond len//2 bytes are cut at the high end
    KC_CHECK_EQ(made(head + "1234567"), std::string("210201" "03" "234567"));
    // not a hex integer
    KC_CHECK_EQ(made(head + "zz"), std::string("ERR: Unable to extract params from: config_spi_shutdown"));
    KC_CHECK_EQ(made(head + "0x"), std::string("ERR: Unable to extract params from: config_spi_shutdown"));
    KC_CHECK_EQ(made(head + "1_"), std::string("ERR: Unable to extract params from: config_spi_shutdown"));
    // 255 bytes fit the length byte, 256 do not (Klipper's list would hold 256 and fail later, in bytes(); here it is refused)
    {
        std::string r255 = made(head + std::string(510, 'f'));
        KC_CHECK_EQ(r255.size(), size_t(2 * (3 + 1 + 255)));
        KC_CHECK_EQ(r255.substr(0, 10), std::string("210201ffff"));
    }
    KC_CHECK_EQ(made(head + std::string(512, 'f')), std::string("ERR: Unable to encode: config_spi_shutdown"));
    // %.*s and a %*s elsewhere take the same text
    KC_CHECK_EQ(made("debug_ping data=0a0b"), std::string("0a" "020a0b"));
}

KC_TEST(cmdenc_int_literals) {
    // int(value, 0): decimal, 0x 0o 0b, sign, single underscores between digits; a leading zero is an error unless the value is zero
    KC_CHECK_EQ(made_with_count("29"), std::string("081d"));
    KC_CHECK_EQ(made_with_count("+5"), std::string("0805"));
    KC_CHECK_EQ(made_with_count("5_0"), std::string("0832"));
    KC_CHECK_EQ(made_with_count("0b11"), std::string("0803"));
    KC_CHECK_EQ(made_with_count("0B11"), std::string("0803"));
    KC_CHECK_EQ(made_with_count("0o17"), std::string("080f"));
    KC_CHECK_EQ(made_with_count("0O17"), std::string("080f"));
    KC_CHECK_EQ(made_with_count("0X1F"), std::string("081f"));
    KC_CHECK_EQ(made_with_count("0x_1f"), std::string("081f"));      // one underscore is allowed right after the prefix
    KC_CHECK_EQ(made_with_count("0x1_f"), std::string("081f"));
    KC_CHECK_EQ(made_with_count("0b_1"), std::string("0801"));
    KC_CHECK_EQ(made_with_count("-1"), std::string("087f"));
    KC_CHECK_EQ(made_with_count("-0x1f"), std::string("0861"));   // -31 & 0x7f
    KC_CHECK_EQ(made_with_count("00"), std::string("0800"));          // zero with leading zeros is still zero
    KC_CHECK_EQ(made_with_count("0_0"), std::string("0800"));
    KC_CHECK_EQ(made_with_count("-0"), std::string("0800"));
    KC_CHECK_EQ(made_with_count("0"), std::string("0800"));
    const std::string bad = "ERR: Unable to extract params from: allocate_oids";
    for (const char* lit : {"010", "0_1", "-010", "0x", "0b", "0o", "0b2", "0o8", "0x1g", "1_", "_1", "1__0", "0x1_", "0x__1", "0x_", "5.0", "1e3", "abc", "", "+", "-", "++5", "+-5", "0_x1", "1 0"})
        KC_CHECK_EQ(made_with_count(lit), bad);
    // the largest and smallest int64 are exact; one beyond has no int64 and is refused (Klipper's Python int would go on)
    KC_CHECK_EQ(made_with_count("9223372036854775807"), std::string("08ffffffff7f"));
    KC_CHECK_EQ(made_with_count("-9223372036854775808"), std::string("088080808000"));
    KC_CHECK_EQ(made_with_count("-0x8000000000000000"), std::string("088080808000"));
    KC_CHECK_EQ(made_with_count("0x7fffffffffffffff"), std::string("08ffffffff7f"));
    std::string r = made_with_count("9223372036854775808");
    CHECK(r.rfind("ERR: ", 0) == 0);
    CHECK(r.find("int64") != std::string::npos);
    r = made_with_count("-9223372036854775809");
    CHECK(r.rfind("ERR: ", 0) == 0);
}

KC_TEST(cmdenc_text_splitting) {
    // str.strip().split(): runs of whitespace (including \x1c-\x1f), later duplicates of a name win
    KC_CHECK_EQ(made("  allocate_oids\tcount=29 \n"), std::string("081d"));
    KC_CHECK_EQ(made("allocate_oids\x1c" "count=29"), std::string("081d"));
    KC_CHECK_EQ(made("allocate_oids count=1 count=29"), std::string("081d"));
    KC_CHECK_EQ(made("allocate_oids count=zz count=29"), std::string("081d"));   // the first value is overwritten before it is converted
    KC_CHECK_EQ(made("allocate_oids count=29 count=zz"), std::string("ERR: Unable to extract params from: allocate_oids"));
    KC_CHECK_EQ(made("allocate_oids count= 29"), std::string("ERR: Unable to extract params from: allocate_oids"));   // "29" has no '='
    KC_CHECK_EQ(made("allocate_oids count==29"), std::string("ERR: Unable to extract params from: allocate_oids"));   // the value is "=29"
    // an extra name the message does not have fails even when every needed one is there
    KC_CHECK_EQ(made("allocate_oids count=29 foo=1"), std::string("ERR: Unable to extract params from: allocate_oids"));
}

KC_TEST(cmdenc_encode_edges) {
    CommandEncoder e(skr2());
    std::string err;
    const MsgDef* qs = skr2().by_name("queue_step");
    const MsgDef* cs = skr2().by_name("config_stepper");
    CHECK(qs && cs);
    if (!qs || !cs) return;
    std::vector<uint8_t> out = {9};
    // positional: too few values fail, extra values are ignored (MessageFormat.encode walks param_types)
    CHECK(!e.encode(*qs, {CmdValue::Int(3), CmdValue::Int(12345)}, out, &err));
    KC_CHECK_EQ(err, std::string("Unable to encode: queue_step"));
    CHECK(out.empty());
    CHECK(e.encode(*qs, {CmdValue::Int(3), CmdValue::Int(12345), CmdValue::Int(4), CmdValue::Int(0), CmdValue::Int(99)}, out, &err));
    KC_CHECK_EQ(hexs(out), std::string("160380e0390400"));
    // a value of the wrong kind
    CHECK(!e.encode(*qs, {CmdValue::Str("3"), CmdValue::Int(1), CmdValue::Int(1), CmdValue::Int(1)}, out, &err));
    KC_CHECK_EQ(err, std::string("Unable to encode: queue_step"));
    CHECK(!e.encode(*qs, {CmdValue::Bytes({3}), CmdValue::Int(1), CmdValue::Int(1), CmdValue::Int(1)}, out, &err));
    KC_CHECK_EQ(err, std::string("Unable to encode: queue_step"));
    // enumerated parameters take keys; an integer is not a key
    CHECK(!e.encode(*cs, {CmdValue::Int(1), CmdValue::Int(5), CmdValue::Str("PB4"), CmdValue::Int(0), CmdValue::Int(0)}, out, &err));
    KC_CHECK_EQ(err, std::string("Unknown value '5' in enumeration 'pin'"));
    CHECK(!e.encode(*cs, {CmdValue::Int(1), CmdValue::Str("nope"), CmdValue::Str("PB4"), CmdValue::Int(0), CmdValue::Int(0)}, out, &err));
    KC_CHECK_EQ(err, std::string("Unknown value 'nope' in enumeration 'pin'"));
    // a buffer parameter takes Bytes only (a text string raises in Python's bytearray(v))
    const MsgDef* ss = skr2().by_name("config_spi_shutdown");
    CHECK(ss != nullptr);
    if (ss) {
        CHECK(e.encode(*ss, {CmdValue::Int(2), CmdValue::Int(1), CmdValue::Bytes({0x0a, 0x0b})}, out, &err));
        KC_CHECK_EQ(hexs(out), std::string("210201020a0b"));
        CHECK(!e.encode(*ss, {CmdValue::Int(2), CmdValue::Int(1), CmdValue::Str("ab")}, out, &err));
        KC_CHECK_EQ(err, std::string("Unable to encode: config_spi_shutdown"));
        CHECK(!e.encode(*ss, {CmdValue::Int(2), CmdValue::Int(1), CmdValue::Int(7)}, out, &err));
        CHECK(!e.encode(*ss, {CmdValue::Int(2), CmdValue::Int(1), CmdValue::Bytes(std::vector<uint8_t>(256, 0))}, out, &err));
        KC_CHECK_EQ(err, std::string("Unable to encode: config_spi_shutdown"));
        CHECK(e.encode(*ss, {CmdValue::Int(2), CmdValue::Int(1), CmdValue::Bytes(std::vector<uint8_t>(255, 7))}, out, &err));
        KC_CHECK_EQ(out.size(), size_t(3 + 1 + 255));
    }
    // encode_by_name: unknown message, a missing name, extra names ignored (the **params of Python), the last of two equal names wins
    CHECK(!e.encode_by_name("nosuch", {}, out, &err));
    KC_CHECK_EQ(err, std::string("Unknown command: nosuch"));
    CHECK(!e.encode_by_name("queue_step", {{"oid", CmdValue::Int(3)}, {"interval", CmdValue::Int(12345)}, {"count", CmdValue::Int(4)}}, out, &err));
    KC_CHECK_EQ(err, std::string("Unable to encode: queue_step"));
    CHECK(out.empty());
    CHECK(e.encode_by_name("queue_step", {{"oid", CmdValue::Int(1)}, {"oid", CmdValue::Int(3)}, {"interval", CmdValue::Int(12345)}, {"count", CmdValue::Int(4)},
                                          {"add", CmdValue::Int(0)}, {"extra", CmdValue::Int(1)}}, out, &err));
    KC_CHECK_EQ(hexs(out), std::string("160380e0390400"));
    // a key with spaces is fine here (not in create_command text)
    CHECK(e.encode_by_name("shutdown", {{"clock", CmdValue::Int(1)}, {"static_string_id", CmdValue::Str("Invalid command")}}, out, &err));
    KC_CHECK_EQ(hexs(out), std::string("660105"));
    // a message without parameters is its id bytes
    CHECK(e.encode(*skr2().by_name("get_uptime"), {}, out, &err));
    KC_CHECK_EQ(hexs(out), std::string("04"));
}

KC_TEST(cmdenc_vectors) {
    const auto rows = kct::read_jsonl(kct::vector_dir() + "/vlq/cmd_encode.jsonl");
    CHECK(rows.size() >= 400);
    CommandEncoder e(skr2());
    std::set<std::string> names_with_bytes, texts;
    size_t n_bytes = 0, n_err = 0;
    for (size_t i = 0; i < rows.size(); i++) {
        const std::string cmd = rows[i].at("cmd").get<std::string>();
        texts.insert(cmd);
        std::vector<uint8_t> out;
        std::string err;
        bool ok = e.create_command(cmd, out, &err);
        if (rows[i].contains("bytes")) {
            n_bytes++;
            const std::string want = rows[i]["bytes"].get<std::string>();
            if (!ok) { g_fail++; printf("FAIL cmd_encode.jsonl line %zu  \"%s\": error \"%s\", want bytes %s\n", i + 1, cmd.c_str(), err.c_str(), want.c_str()); }
            else if (hexs(out) != want) { g_fail++; printf("FAIL cmd_encode.jsonl line %zu  \"%s\": %s != %s\n", i + 1, cmd.c_str(), hexs(out).c_str(), want.c_str()); }
            else g_pass++;
            if (ok && !out.empty()) {
                DecodedMsg m;
                std::string derr;
                if (decode_payload(skr2(), out.data(), out.size(), m, &derr) && m.def) names_with_bytes.insert(m.def->name);
            }
        } else {
            n_err++;
            const std::string want = rows[i].at("err").get<std::string>();
            if (ok) { g_fail++; printf("FAIL cmd_encode.jsonl line %zu  \"%s\": encoded, want error \"%s\"\n", i + 1, cmd.c_str(), want.c_str()); }
            else if (err != want) { g_fail++; printf("FAIL cmd_encode.jsonl line %zu  \"%s\": error \"%s\" != \"%s\"\n", i + 1, cmd.c_str(), err.c_str(), want.c_str()); }
            else g_pass++;
        }
    }
    CHECK(n_bytes >= 350);
    CHECK(n_err >= 30);
    // every command name of the dictionary is encoded at least once (a response needs no line: the two that take the enumeration
    // static_string_id have keys with spaces, which a text command cannot carry)
    auto j = nlohmann::json::parse(testdata::kSkr2DictJson);
    for (const char* section : {"commands"})
        for (auto it = j[section].begin(); it != j[section].end(); ++it) {
            std::string name = it.key().substr(0, it.key().find(' '));
            if (!names_with_bytes.count(name)) { g_fail++; printf("FAIL cmd_encode.jsonl has no encoded line for %s\n", name.c_str()); }
        }
    // the pinned cases of the brief
    for (const char* pin : {"allocate_oids count=010", "allocate_oids count=0_1", "allocate_oids count=5_0", "allocate_oids count=+5", "allocate_oids count=0x",
                            "allocate_oids count=0b11", "allocate_oids count=0o17", "config_spi_shutdown oid=2 spi_oid=1 shutdown_msg=abc",
                            "config_spi_shutdown oid=2 spi_oid=1 shutdown_msg=", "config_spi_shutdown oid=2 spi_oid=1 shutdown_msg=0x1f", ""})
        if (!texts.count(pin)) { g_fail++; printf("FAIL cmd_encode.jsonl lacks the pinned case \"%s\"\n", pin); }
}
