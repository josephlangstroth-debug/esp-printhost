// SPDX-License-Identifier: GPL-3.0-only
// Task P1.8: PyVlq, the port of msgproto.py PT_uint32.encode/parse, unit prefix pyvlq_.
#include "../kctest.h"
#include "../kctest_json.h"
#include <ph/kc/pyvlq.h>
#include <ph/wire.h>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

using ph::kc::PT;
using ph::kc::PyVlq;

namespace {

std::string hexs(const std::vector<uint8_t>& v) {
    static const char d[] = "0123456789abcdef";
    std::string s;
    for (uint8_t b : v) { s += d[b >> 4]; s += d[b & 15]; }
    return s;
}

std::vector<uint8_t> unhex(const std::string& s) {
    std::vector<uint8_t> v;
    for (size_t i = 0; i + 1 < s.size(); i += 2) v.push_back(static_cast<uint8_t>(std::stoi(s.substr(i, 2), nullptr, 16)));
    return v;
}

PT pt_of(const std::string& n) {
    if (n == "U32") return PT::U32;
    if (n == "I32") return PT::I32;
    if (n == "U16") return PT::U16;
    if (n == "I16") return PT::I16;
    if (n == "Byte") return PT::Byte;
    throw std::runtime_error("unknown pt '" + n + "'");
}

bool is_signed_pt(PT t) { return t == PT::I32 || t == PT::I16; }

// the decode result of the first line of decode.jsonl with this pt and byte string (made by Klipper's own parse)
int64_t klipper_decode(const std::string& pt, const std::string& bytes) {
    for (const auto& l : kct::read_jsonl(kct::vector_dir() + "/vlq/decode.jsonl"))
        if (l.at("pt").get<std::string>() == pt && l.at("bytes").get<std::string>() == bytes) return l.at("out").get<int64_t>();
    throw std::runtime_error("decode.jsonl has no line for " + pt + " " + bytes);
}

bool dec(const std::string& hex, bool is_signed, int64_t& out) {
    std::vector<uint8_t> b = unhex(hex);
    size_t pos = 0;
    return PyVlq::decode(b.data(), b.size(), pos, is_signed, out);
}

}  // namespace

KC_TEST(pyvlq_encode_known) {
    struct { int64_t v; const char* hex; } t[] = {{0,"00"},{95,"5f"},{96,"8060"},{-32,"60"},{-33,"ff5f"},{12287,"df7f"},{12288,"80e000"},
      {-4096,"e000"},{-4097,"ffdf7f"},{1572863,"dfff7f"},{1572864,"80e08000"},{-524288,"e08000"},{-524289,"ffdfff7f"},{201326591,"dfffff7f"},{201326592,"80e0808000"},
      {-67108864,"e0808000"},{-67108865,"ffdfffff7f"},{4294967295,"8fffffff7f"},{2832712703,"8ac6df877f"},{7127679999,"9ac6df877f"},{7085679999,"9ab2dbca7f"},
      {34359738368,"8080808000"},{-1,"7f"},{-30,"62"},{9223372036854775807,"ffffffff7f"}};
    for (auto& c : t) { std::vector<uint8_t> o; PyVlq::encode(o, c.v); KC_CHECK_EQ(hexs(o), std::string(c.hex)); }
}

KC_TEST(pyvlq_encode_typed_is_the_same_for_every_integer_pt) {
    for (PT t : {PT::U32, PT::I32, PT::U16, PT::I16, PT::Byte}) {
        std::vector<uint8_t> a, b;
        PyVlq::encode(a, 7127679999LL);
        PyVlq::encode(b, t, 7127679999LL);
        KC_CHECK_EQ(hexs(b), hexs(a));
    }
    std::vector<uint8_t> o;
    bool threw = false;
    try { PyVlq::encode(o, PT::Str, 1); } catch (const std::invalid_argument&) { threw = true; }
    KC_CHECK_EQ(threw, true);
    KC_CHECK_EQ(o.size(), 0);
}

KC_TEST(pyvlq_high_bits_land_in_first_byte) {
    // SPEC 5.4.4: a clock above 2^32 keeps bits 28-34 in the first byte; 7127679999 = 2832712703 + 2^32 differs from it in byte 0 only
    std::vector<uint8_t> lo, hi, narrow;
    PyVlq::encode(lo, 2832712703LL);
    PyVlq::encode(hi, 7127679999LL);
    KC_CHECK_EQ(hexs(lo), std::string("8ac6df877f"));
    KC_CHECK_EQ(hexs(hi), std::string("9ac6df877f"));
    KC_CHECK_EQ(lo.size(), hi.size());
    for (size_t i = 1; i < lo.size(); i++) KC_CHECK_EQ(hi[i], lo[i]);
    KC_CHECK_EQ(hi[0] ^ lo[0], 0x10);
    // the repo's 32-bit ph::vlq_encode truncates to int32 first: both values give the same bytes, and the first byte is neither 8a nor 9a (the
    // brief expected the 8a form; the int32 conversion of 2832712703 is negative, so it takes the sign-extended path: fa)
    ph::Bytes w, w2;
    ph::vlq_encode(w, 7127679999LL);
    ph::vlq_encode(w2, 2832712703LL);
    KC_CHECK_EQ(hexs(w), hexs(w2));
    KC_CHECK_EQ(hexs(w), std::string("fac6df877f"));
}

KC_TEST(pyvlq_max_length) {
    KC_CHECK_EQ(PyVlq::max_length(PT::U32), 5);
    KC_CHECK_EQ(PyVlq::max_length(PT::I32), 5);
    KC_CHECK_EQ(PyVlq::max_length(PT::U16), 3);
    KC_CHECK_EQ(PyVlq::max_length(PT::I16), 3);
    KC_CHECK_EQ(PyVlq::max_length(PT::Byte), 2);
    KC_CHECK_EQ(PyVlq::max_length(PT::Str), 64);
    KC_CHECK_EQ(PyVlq::max_length(PT::ProgmemBuf), 64);
    KC_CHECK_EQ(PyVlq::max_length(PT::Buf), 64);
}

KC_TEST(pyvlq_encode_string) {
    std::vector<uint8_t> o;
    PyVlq::encode_string(o, reinterpret_cast<const uint8_t*>("abc"), 3);
    KC_CHECK_EQ(hexs(o), std::string("03616263"));
    o.clear();
    PyVlq::encode_string(o, reinterpret_cast<const uint8_t*>(""), 0);
    KC_CHECK_EQ(hexs(o), std::string("00"));
    o.clear();
    std::vector<uint8_t> z(255, 0xaa);
    PyVlq::encode_string(o, z.data(), z.size());
    KC_CHECK_EQ(o.size(), 256);
    KC_CHECK_EQ(o[0], 0xff);
    bool threw = false;
    std::vector<uint8_t> big(256, 0);
    try { PyVlq::encode_string(o, big.data(), big.size()); } catch (const std::length_error&) { threw = true; }
    KC_CHECK_EQ(threw, true);
}

KC_TEST(pyvlq_decode_masks_unsigned) {
    int64_t v = 0;
    KC_CHECK_EQ(dec("9ac6df877f", false, v), true);
    KC_CHECK_EQ(v, 2832712703LL);
    KC_CHECK_EQ(dec("9ac6df877f", true, v), true);
    KC_CHECK_EQ(v, klipper_decode("I32", "9ac6df877f"));
    KC_CHECK_EQ(v, 7127679999LL);
    KC_CHECK_EQ(dec("80", false, v), false);                  // a continuation byte with nothing after it
    KC_CHECK_EQ(dec("80", true, v), false);
    KC_CHECK_EQ(dec("", false, v), false);
    KC_CHECK_EQ(dec("8080", false, v), false);
    KC_CHECK_EQ(dec("7f", false, v), true);                   // PT_byte.parse masks like every unsigned PT
    KC_CHECK_EQ(v, 4294967295LL);
    KC_CHECK_EQ(dec("7f", true, v), true);
    KC_CHECK_EQ(v, -1);
    KC_CHECK_EQ(klipper_decode("Byte", "7f"), 4294967295LL);   // the pinned line made by Klipper's PT_byte.parse
}

KC_TEST(pyvlq_decode_position_and_truncation) {
    const std::vector<uint8_t> b = unhex("5f8060ff5f");       // 95, 96, -33 back to back
    size_t pos = 0;
    int64_t v = 0;
    KC_CHECK_EQ(PyVlq::decode(b.data(), b.size(), pos, true, v), true);  KC_CHECK_EQ(v, 95);  KC_CHECK_EQ(pos, 1);
    KC_CHECK_EQ(PyVlq::decode(b.data(), b.size(), pos, true, v), true);  KC_CHECK_EQ(v, 96);  KC_CHECK_EQ(pos, 3);
    KC_CHECK_EQ(PyVlq::decode(b.data(), b.size(), pos, true, v), true);  KC_CHECK_EQ(v, -33); KC_CHECK_EQ(pos, 5);
    KC_CHECK_EQ(PyVlq::decode(b.data(), b.size(), pos, true, v), false);  KC_CHECK_EQ(pos, 5);   // pos == len
    pos = 4;                                                  // len 4 ends before the byte at pos: nothing to read
    KC_CHECK_EQ(PyVlq::decode(b.data(), 4, pos, true, v), false);
    KC_CHECK_EQ(pos, 4);
    pos = 3;                                                  // "ff" at 3, its last byte cut off by len 4
    v = 12345;
    KC_CHECK_EQ(PyVlq::decode(b.data(), 4, pos, true, v), false);
    KC_CHECK_EQ(pos, 3);
    KC_CHECK_EQ(v, 12345);                                    // out untouched on failure
}

KC_TEST(pyvlq_roundtrip_signed_range) {
    // every value of the 32-bit signed range that encode keeps within 5 bytes round-trips through a signed decode (sampled)
    for (int64_t v : {int64_t(0), int64_t(1), int64_t(-1), int64_t(95), int64_t(96), int64_t(-32), int64_t(-33), int64_t(2147483647), int64_t(-2147483648LL),
                      int64_t(123456789), int64_t(-123456789), int64_t(4294967295LL)}) {
        std::vector<uint8_t> o;
        PyVlq::encode(o, v);
        size_t pos = 0;
        int64_t back = 0;
        KC_CHECK_EQ(PyVlq::decode(o.data(), o.size(), pos, true, back), true);
        KC_CHECK_EQ(back, v);
        KC_CHECK_EQ(pos, o.size());
    }
}

KC_TEST(pyvlq_vectors) {
    size_t enc = 0, decn = 0;
    bool pt_seen[5] = {false, false, false, false, false};
    bool pinned = false;
    for (const auto& l : kct::read_jsonl(kct::vector_dir() + "/vlq/encode.jsonl")) {
        enc++;
        const PT t = pt_of(l.at("pt").get<std::string>());
        pt_seen[static_cast<int>(t)] = true;
        std::vector<uint8_t> o;
        PyVlq::encode(o, t, l.at("v").get<int64_t>());
        const std::string want = l.at("bytes").get<std::string>();
        if (hexs(o) == want) g_pass++;
        else { g_fail++; printf("FAIL %s:%d  encode %s %s: %s != %s\n", __FILE__, __LINE__, l.at("pt").get<std::string>().c_str(), l.at("v").dump().c_str(), hexs(o).c_str(), want.c_str()); }
    }
    KC_CHECK_EQ(enc >= 2000, true);
    for (const auto& l : kct::read_jsonl(kct::vector_dir() + "/vlq/decode.jsonl")) {
        decn++;
        const PT t = pt_of(l.at("pt").get<std::string>());
        pt_seen[static_cast<int>(t)] = true;
        const std::string bytes = l.at("bytes").get<std::string>();
        int64_t got = 0;
        bool ok = dec(bytes, is_signed_pt(t), got);
        const int64_t want = l.at("out").get<int64_t>();
        if (ok && got == want) g_pass++;
        else { g_fail++; printf("FAIL %s:%d  decode %s %s: %s %lld != %lld\n", __FILE__, __LINE__, l.at("pt").get<std::string>().c_str(), bytes.c_str(), ok ? "got" : "false,", (long long)got, (long long)want); }
        if (l.at("pt").get<std::string>() == "Byte" && bytes == "7f" && want == 4294967295LL) pinned = true;
    }
    KC_CHECK_EQ(decn >= 2000, true);
    for (int i = 0; i < 5; i++) KC_CHECK_EQ(pt_seen[i], true);
    KC_CHECK_EQ(pinned, true);
}
