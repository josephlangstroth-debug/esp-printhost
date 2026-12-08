// SPDX-License-Identifier: GPL-3.0-only
// Task P1.15: M-record JSON lines and hexfloat (contract sections 3.6 and 4.2), unit prefix chanm_.
#include "p1util.h"   // first: it declares kc_*_fma weak, and a weak declaration after the first use (numstream.h) is an error
#include "numstream.h"
#include "../golden/skr2_dict.h"
#include <ph/kc/chan_m.h>
#include <ph/kc/cmdenc.h>
#include <ph/kc/dictionary.h>
#include <ph/kc/mcu_msg.h>
#include <ph/kc/sha256.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

const Dictionary& skr2() {
    static Dictionary d;
    static bool ok = [] { std::string e; return d.load_json(testdata::kSkr2DictJson, &e); }();
    if (!ok) { g_fail++; printf("FAIL %s:%d  the SKR2 dictionary does not load\n", __FILE__, __LINE__); }
    return d;
}

std::vector<uint8_t> unhex(const std::string& h) {
    std::vector<uint8_t> v;
    for (size_t i = 0; i + 1 < h.size(); i += 2) v.push_back(static_cast<uint8_t>(std::stoi(h.substr(i, 2), nullptr, 16)));
    return v;
}

McuMsg msg(const std::string& hex, uint64_t min_clock = 0, uint64_t req_clock = 0, uint64_t notify_id = 0) {
    McuMsg m;
    m.bytes = unhex(hex);
    m.min_clock = min_clock;
    m.req_clock = req_clock;
    m.notify_id = notify_id;
    return m;
}

// what write_m_jsonl writes for the sink, through a temporary file
std::string render(const RecordingSink& s) {
    std::FILE* f = std::tmpfile();
    if (!f) { g_fail++; printf("FAIL %s:%d  tmpfile() failed\n", __FILE__, __LINE__); return std::string(); }
    write_m_jsonl(f, s, skr2());
    std::fflush(f);
    std::rewind(f);
    std::string out;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    std::fclose(f);
    return out;
}

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> v;
    std::istringstream in(text);
    std::string l;
    while (std::getline(in, l)) v.push_back(l);
    return v;
}

std::vector<uint8_t> made(const std::string& text) {
    CommandEncoder e(skr2());
    std::vector<uint8_t> out;
    std::string err;
    if (!e.create_command(text, out, &err)) { g_fail++; printf("FAIL %s:%d  create_command(\"%s\"): %s\n", __FILE__, __LINE__, text.c_str(), err.c_str()); }
    return out;
}

const char* const kLineC =
    "{\"i\":0,\"q\":0,\"phase\":\"C\",\"py\":true,\"name\":\"allocate_oids\",\"bytes\":\"081d\",\"args\":[[\"count\",29]],\"min_clock\":0,\"req_clock\":0,\"notify_id\":0}";
const char* const kLineR =
    "{\"i\":1,\"q\":1,\"phase\":\"R\",\"py\":false,\"name\":\"queue_step\",\"bytes\":\"160380e0390400\","
    "\"args\":[[\"oid\",3],[\"interval\",12345],[\"count\",4],[\"add\",0]],\"min_clock\":7,\"req_clock\":9,\"notify_id\":0}";

}  // namespace

KC_TEST(chanm_hexfloat_forms) {
    KC_CHECK_EQ(hexfloat(2.0), "0x1.0000000000000p+1");
    KC_CHECK_EQ(hexfloat(0.1), "0x1.999999999999ap-4");
    KC_CHECK_EQ(hexfloat(-0.0), "-0x0.0p+0");
    KC_CHECK_EQ(hexfloat(0.0), "0x0.0p+0");
    KC_CHECK_EQ(hexfloat(5e-324), "0x0.0000000000001p-1022");
    KC_CHECK_EQ(hexfloat(INFINITY), "inf");
    KC_CHECK_EQ(hexfloat(-INFINITY), "-inf");
    KC_CHECK_EQ(hexfloat(NAN), "nan");
}

KC_TEST(chanm_hexfloat_edges) {
    using L = std::numeric_limits<double>;
    KC_CHECK_EQ(hexfloat(1.0), "0x1.0000000000000p+0");
    KC_CHECK_EQ(hexfloat(-2.5), "-0x1.4000000000000p+1");
    KC_CHECK_EQ(hexfloat(L::max()), "0x1.fffffffffffffp+1023");
    KC_CHECK_EQ(hexfloat(L::min()), "0x1.0000000000000p-1022");
    KC_CHECK_EQ(hexfloat(L::denorm_min()), "0x0.0000000000001p-1022");
    KC_CHECK_EQ(hexfloat(-L::denorm_min()), "-0x0.0000000000001p-1022");
    KC_CHECK_EQ(hexfloat(p1::double_of_bits(0x000fffffffffffffull)), "0x0.fffffffffffffp-1022");   // the largest subnormal
    KC_CHECK_EQ(hexfloat(std::ldexp(1.0, -1)), "0x1.0000000000000p-1");
    KC_CHECK_EQ(hexfloat(std::ldexp(1.0, 100)), "0x1.0000000000000p+100");
    KC_CHECK_EQ(hexfloat(-NAN), "nan");   // a NaN prints no sign
    KC_CHECK_EQ(hexfloat(p1::double_of_bits(0x7ff0000000000001ull)), "nan");
}

KC_TEST(chanm_hexfloat_matches_cpython) {
    const std::string path = kct::golden_dir() + "/num/hexfloat-1.sha";
    std::ifstream in(path);
    if (!in) {
        const std::string why = "missing " + path + "; generate it with: host/tools/kc_ref/kc_noble.sh --name s2-p1-t15 --time 5 --fetch golden-num:$PWD/host/test/kc/golden/num "
            "-- 'python3 host/tools/kc_num/gen_streams.py hexfloat --seed 1 --n 100000 --out host/test/kc/golden/num/hexfloat-1.sha && "
            "rm -rf $KC_WORK/golden-num && cp -r host/test/kc/golden/num $KC_WORK/golden-num'";
        KC_SKIP(why.c_str());
    }
    std::string want;
    in >> want;
    p1::XorShift rng(1);
    Sha256 h;   // line by line: no multi-megabyte string, so the heap the later tests run on stays as small as it was
    for (int k = 0; k < 100000; k++) {
        const std::string line = hexfloat(p1::draw(rng, 3)) + "\n";
        h.update(line.data(), line.size());
    }
    uint8_t digest[32];
    h.final(digest);
    std::string got;
    for (uint8_t b : digest) { static const char d[] = "0123456789abcdef"; got += d[b >> 4]; got += d[b & 15]; }
    KC_CHECK_EQ(got, want);
}

KC_TEST(chanm_parse_hexfloat_roundtrip) {
    p1::XorShift rng(7);
    size_t bad = 0;
    for (int dist = 0; dist < 4; dist++) {
        for (int k = 0; k < 5000; k++) {
            const double x = p1::draw(rng, dist);
            double y = 12345.0;
            if (!parse_hexfloat(hexfloat(x), y) || p1::bits_of_double(x) != p1::bits_of_double(y)) bad++;
            const double nx = -x;
            if (!parse_hexfloat(hexfloat(nx), y) || p1::bits_of_double(nx) != p1::bits_of_double(y)) bad++;
        }
    }
    KC_CHECK_EQ(bad, 0u);
    using L = std::numeric_limits<double>;
    for (double x : {0.0, -0.0, 1.0, L::max(), -L::max(), L::min(), L::denorm_min(), -L::denorm_min(), p1::double_of_bits(0x000fffffffffffffull)}) {
        double y = 1.5;
        KC_CHECK_EQ(parse_hexfloat(hexfloat(x), y), true);
        KC_CHECK_BITS_EQ(y, x);
    }
    double y = 0;
    KC_CHECK_EQ(parse_hexfloat("inf", y), true);
    KC_CHECK_EQ(y, INFINITY);
    KC_CHECK_EQ(parse_hexfloat("-inf", y), true);
    KC_CHECK_EQ(y, -INFINITY);
    KC_CHECK_EQ(parse_hexfloat("nan", y), true);
    KC_CHECK_EQ(std::isnan(y), true);
    KC_CHECK_EQ(parse_hexfloat("0x1p+1", y), true);   // a literal without a fraction is a hexadecimal literal too
    KC_CHECK_EQ(y, 2.0);
}

KC_TEST(chanm_parse_hexfloat_rejects) {
    const char* const bad[] = {"", "-", "0x", "0x1", "0x1p", "0x1p+", "0xp+1", "0x.p+1", " 0x1p+0", "0x1p+0 ", "+0x1p+0", "infinity", "-nan", "INF", "NaN",
                               "1.5", "0x1p+0x", "0x1.8p+1z", "0x1p+3000", "-0x1p+3000", "0xg.0p+0", "nan(1)"};
    for (const char* s : bad) {
        double y = 42.0;
        const bool ok = parse_hexfloat(s, y);
        if (ok) { g_fail++; printf("FAIL %s:%d  parse_hexfloat(\"%s\") accepted\n", __FILE__, __LINE__, s); }
        else g_pass++;
        KC_CHECK_EQ(y, 42.0);   // unchanged on a rejection
    }
}

KC_TEST(chanm_write_exact_lines) {
    RecordingSink s;
    const uint32_t cq0 = s.alloc_command_queue();
    s.alloc_command_queue();
    McuMsg a = msg("081d");
    a.cq = cq0;
    s.send(a);
    s.mark_ready();
    const McuMsg batch[1] = {msg("160380e0390400", 7, 9)};
    s.send_batch(1, batch, 1);
    const auto lines = split_lines(render(s));
    KC_CHECK_EQ(lines.size(), 2u);
    if (lines.size() == 2) {
        KC_CHECK_EQ(lines[0], kLineC);
        KC_CHECK_EQ(lines[1], kLineR);
    }
}

KC_TEST(chanm_write_case_key) {
    RecordingSink s;
    const uint32_t cq0 = s.alloc_command_queue();
    s.alloc_command_queue();
    McuMsg a = msg("081d");
    a.cq = cq0;
    s.send(a);
    s.mark_ready();
    s.set_case(2);
    const McuMsg batch[1] = {msg("160380e0390400", 7, 9)};
    s.send_batch(1, batch, 1);
    const auto lines = split_lines(render(s));
    KC_CHECK_EQ(lines.size(), 2u);
    if (lines.size() == 2) {
        KC_CHECK_EQ(lines[0], kLineC);   // no case set yet: no key
        KC_CHECK_EQ(lines[1],
            "{\"i\":1,\"case\":2,\"q\":1,\"phase\":\"R\",\"py\":false,\"name\":\"queue_step\",\"bytes\":\"160380e0390400\","
            "\"args\":[[\"oid\",3],[\"interval\",12345],[\"count\",4],[\"add\",0]],\"min_clock\":7,\"req_clock\":9,\"notify_id\":0}");
    }
}

KC_TEST(chanm_write_enum_and_buffer_args) {
    RecordingSink t;
    McuMsg dig;
    dig.bytes = made("config_digital_out oid=1 pin=PB5 value=0 default_value=0 max_duration=0");
    t.send(dig);
    McuMsg spi;
    spi.bytes = made("spi_send oid=3 data=0a0b");
    t.send(spi);
    const auto lines = split_lines(render(t));
    KC_CHECK_EQ(lines.size(), 2u);
    if (lines.size() == 2) {
        KC_CHECK_EQ(lines[0].find("\"name\":\"config_digital_out\"") != std::string::npos, true);
        KC_CHECK_EQ(lines[0].find("[\"pin\",\"PB5\"]") != std::string::npos, true);   // an enumeration is written as its key
        KC_CHECK_EQ(lines[1].find("\"name\":\"spi_send\"") != std::string::npos, true);
        KC_CHECK_EQ(lines[1].find("[\"data\",\"0a0b\"]") != std::string::npos, true);   // a buffer as lowercase hex
        std::vector<MRec> recs;
        std::string err;
        std::istringstream in(render(t));
        KC_CHECK_EQ(read_m_jsonl(in, recs, &err), true);
        KC_CHECK_EQ(recs.size(), 2u);
        if (recs.size() == 2) {
            KC_CHECK_EQ(recs[0].args_json[1].first, "pin");
            KC_CHECK_EQ(recs[0].args_json[1].second, "\"PB5\"");   // a string value keeps its quotes
            KC_CHECK_EQ(recs[1].args_json[1].second, "\"0a0b\"");
        }
    }
}

KC_TEST(chanm_read_roundtrip) {
    const std::string text = std::string(kLineC) + "\n" + kLineR + "\n";
    std::istringstream in(text);
    std::vector<MRec> r;
    std::string err;
    KC_CHECK_EQ(read_m_jsonl(in, r, &err), true);
    KC_CHECK_EQ(r.size(), 2u);
    if (r.size() != 2) return;
    KC_CHECK_EQ(r[0].i, 0);
    KC_CHECK_EQ(r[0].case_id, 0);
    KC_CHECK_EQ(r[0].q, 0);
    KC_CHECK_EQ(r[0].q_null, false);
    KC_CHECK_EQ(r[0].phase, 'C');
    KC_CHECK_EQ(r[0].py, true);
    KC_CHECK_EQ(r[0].name, "allocate_oids");
    KC_CHECK_EQ(r[0].bytes_hex, "081d");
    KC_CHECK_EQ(r[0].args_json.size(), 1u);
    if (r[0].args_json.size() == 1) {
        KC_CHECK_EQ(r[0].args_json[0].first, "count");
        KC_CHECK_EQ(r[0].args_json[0].second, "29");
    }
    KC_CHECK_EQ(r[0].has_min, true);
    KC_CHECK_EQ(r[0].has_req, true);
    KC_CHECK_EQ(r[0].min_clock, 0u);
    KC_CHECK_EQ(r[1].i, 1);
    KC_CHECK_EQ(r[1].q, 1);
    KC_CHECK_EQ(r[1].phase, 'R');
    KC_CHECK_EQ(r[1].py, false);
    KC_CHECK_EQ(r[1].name, "queue_step");
    KC_CHECK_EQ(r[1].bytes_hex, "160380e0390400");
    KC_CHECK_EQ(r[1].args_json.size(), 4u);
    if (r[1].args_json.size() == 4) {
        KC_CHECK_EQ(r[1].args_json[1].first, "interval");
        KC_CHECK_EQ(r[1].args_json[1].second, "12345");
    }
    KC_CHECK_EQ(r[1].min_clock, 7u);
    KC_CHECK_EQ(r[1].req_clock, 9u);
    KC_CHECK_EQ(r[1].notify_id, 0u);

    // a reference S record: null queue and clocks, producer keys the reader ignores (nested values included), case given
    std::istringstream in2(
        "\n{\"i\":4519,\"case\":3,\"q\":null,\"phase\":\"R\",\"py\":false,\"name\":\"queue_step\",\"bytes\":\"160380e0390400\","
        "\"args\":[[\"oid\",8],[\"interval\",12345],[\"count\",4],[\"add\",0]],\"min_clock\":null,\"req_clock\":null,\"notify_id\":null,"
        "\"fo\":7,\"cls\":\"S\",\"text\":\"queue_step oid=8 \\\"x\\\" \\u00e9\",\"extra\":{\"a\":[1,2.5e3,\"x\\\"y\",null,true,{}],\"b\":[]}}\r\n\n");
    std::vector<MRec> r2;
    KC_CHECK_EQ(read_m_jsonl(in2, r2, &err), true);
    KC_CHECK_EQ(r2.size(), 1u);
    if (r2.size() == 1) {
        KC_CHECK_EQ(r2[0].i, 4519);
        KC_CHECK_EQ(r2[0].case_id, 3);
        KC_CHECK_EQ(r2[0].q_null, true);
        KC_CHECK_EQ(r2[0].has_min, false);
        KC_CHECK_EQ(r2[0].has_req, false);
        KC_CHECK_EQ(r2[0].notify_id, 0u);
        KC_CHECK_EQ(r2[0].name, "queue_step");
    }
}

KC_TEST(chanm_read_errors) {
    struct Bad { const char* text; const char* why; };
    const Bad bad[] = {
        {"not json", "expected '{'"},
        {"{\"i\":0}", "missing key \"q\""},
        {"{\"i\":0,\"q\":0,\"phase\":\"X\",\"py\":true,\"name\":\"n\",\"bytes\":\"\",\"args\":[]}", "phase must be"},
        {"{\"i\":0,\"q\":0,\"phase\":\"C\",\"py\":true,\"name\":\"n\",\"bytes\":\"\",\"args\":[],\"min_clock\":-1}", "expected a non-negative integer"},
        {"{\"i\":0,\"q\":0,\"phase\":\"C\",\"py\":true,\"name\":\"n\",\"bytes\":\"\",\"args\":[],\"min_clock\":18446744073709551616}", "integer out of range"},
        {"{\"i\":0,\"q\":0,\"phase\":\"C\",\"py\":true,\"name\":\"n\",\"bytes\":\"\",\"args\":[],\"req_clock\":1.5}", "expected an integer"},
        {"{\"i\":0,\"q\":0,\"phase\":\"C\",\"py\":true,\"name\":\"n\",\"bytes\":\"\",\"args\":[[\"a\",1.5]]}", "expected an integer"},
        {"{\"i\":0,\"q\":0,\"phase\":\"C\",\"py\":true,\"name\":\"n\",\"bytes\":\"\",\"args\":[]} x", "text after the record"},
        {"{\"i\":0,\"q\":0,\"phase\":\"C\",\"py\":true,\"name\":\"n\",\"bytes\":\"", "unterminated string"},
    };
    for (const Bad& b : bad) {
        std::istringstream in(std::string(kLineC) + "\n" + b.text + "\n");
        std::vector<MRec> r;
        std::string err;
        const bool ok = read_m_jsonl(in, r, &err);
        if (ok) { g_fail++; printf("FAIL %s:%d  accepted: %s\n", __FILE__, __LINE__, b.text); continue; }
        g_pass++;
        const std::string want = std::string("line 2: ") + b.why;
        if (err.compare(0, want.size(), want) == 0) g_pass++;
        else { g_fail++; printf("FAIL %s:%d  error \"%s\" does not start with \"%s\" for %s\n", __FILE__, __LINE__, err.c_str(), want.c_str(), b.text); }
        KC_CHECK_EQ(r.size(), 1u);   // the record before the bad line was read
    }
}

KC_TEST(chanm_unknown_msgid_throws) {
    RecordingSink s;
    s.send(msg("807e"));   // msgid 126 (VLQ 80 7e); the single byte 7e is msgid -2, sensor_bulk_status of this dictionary
    std::FILE* f = std::tmpfile();
    bool threw = false;
    std::string what;
    try {
        write_m_jsonl(f, s, skr2());
    } catch (const std::runtime_error& e) {
        threw = true;
        what = e.what();
    }
    std::fclose(f);
    KC_CHECK_EQ(threw, true);
    KC_CHECK_EQ(what, "unknown msgid 126");
}

KC_TEST(chanm_write_undecodable_payload) {
    // a known msgid with its parameters missing (16 queue_step, 7e sensor_bulk_status), trailing bytes after the last parameter, and an empty payload:
    // all runtime_error, none "unknown msgid"
    for (const char* hex : {"16", "081d00", "", "7e"}) {
        RecordingSink s;
        s.send(msg(hex));
        std::FILE* f = std::tmpfile();
        bool threw = false;
        std::string what;
        try {
            write_m_jsonl(f, s, skr2());
        } catch (const std::runtime_error& e) {
            threw = true;
            what = e.what();
        }
        std::fclose(f);
        if (!threw) { g_fail++; printf("FAIL %s:%d  payload \"%s\" was written\n", __FILE__, __LINE__, hex); }
        else g_pass++;
        KC_CHECK_EQ(what.find("unknown msgid"), std::string::npos);
    }
}

KC_TEST(chanm_read_large_integers_exact) {
    const std::string line =
        "{\"i\":0,\"q\":1,\"phase\":\"R\",\"py\":true,\"name\":\"trsync_start\",\"bytes\":\"00\","
        "\"args\":[[\"oid\",7],[\"report_clock\",4294967296005],[\"report_ticks\",9007199254740993],[\"expire_reason\",1]],"
        "\"min_clock\":18446744073709551615,\"req_clock\":9007199254740993,\"notify_id\":0}\n";
    std::istringstream in(line);
    std::vector<MRec> r;
    std::string err;
    KC_CHECK_EQ(read_m_jsonl(in, r, &err), true);
    KC_CHECK_EQ(r.size(), 1u);
    if (r.size() != 1) return;
    KC_CHECK_EQ(r[0].min_clock, UINT64_MAX);
    KC_CHECK_EQ(r[0].req_clock, 9007199254740993ull);
    KC_CHECK_EQ(r[0].args_json.size(), 4u);
    if (r[0].args_json.size() == 4) {
        KC_CHECK_EQ(r[0].args_json[1].second, "4294967296005");
        KC_CHECK_EQ(r[0].args_json[2].second, "9007199254740993");
    }

    // and back out: a record with those clocks (and a 64-bit notify id) is written with the same integers
    RecordingSink s;
    McuMsg m;
    m.bytes = made("trsync_start oid=7 report_clock=4294967296005 report_ticks=9007199254740993 expire_reason=1");
    m.min_clock = UINT64_MAX;
    m.req_clock = 9007199254740993ull;
    m.notify_id = 9007199254740993ull;
    s.send(m);
    const std::string out = render(s);
    KC_CHECK_EQ(out.find("\"min_clock\":18446744073709551615,\"req_clock\":9007199254740993,\"notify_id\":9007199254740993}\n") != std::string::npos, true);
    std::istringstream in2(out);
    std::vector<MRec> r2;
    KC_CHECK_EQ(read_m_jsonl(in2, r2, &err), true);
    KC_CHECK_EQ(r2.size(), 1u);
    if (r2.size() == 1) {
        KC_CHECK_EQ(r2[0].name, "trsync_start");
        KC_CHECK_EQ(r2[0].min_clock, UINT64_MAX);
        KC_CHECK_EQ(r2[0].req_clock, 9007199254740993ull);
        KC_CHECK_EQ(r2[0].notify_id, 9007199254740993ull);
        KC_CHECK_EQ(r2[0].args_json[0].second, "7");
        KC_CHECK_EQ(r2[0].args_json[1].second, "5");   // unsigned arguments are masked to 32 bits in the writer's decode, as Klipper's parse does
    }
}
