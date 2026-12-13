// SPDX-License-Identifier: GPL-3.0-only
// Task P1.6: the stream-hash machinery of numstream.h (xorshift64*, distributions, block lines, NaN and overflow rules, recorded inputs).
#include "p1util.h"   // first: it declares kc_*_fma weak, and a weak declaration after the first use (numstream.h) is an error
#include "numstream.h"
#include <cmath>
#include <fstream>
#include <sstream>

using namespace p1;

namespace {
bool is_hash_line(const std::string& l, const std::string& index, const std::string& count) {
    const std::string head = index + "\t" + count + "\t";
    if (l.size() != head.size() + 64 || l.compare(0, head.size(), head) != 0) return false;
    for (size_t i = head.size(); i < l.size(); i++)
        if (!((l[i] >= '0' && l[i] <= '9') || (l[i] >= 'a' && l[i] <= 'f'))) return false;
    return true;
}
bool is_hex16(const std::string& l) {
    if (l.size() != 16) return false;
    for (char c : l)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}
}  // namespace

KC_TEST(numstream_xorshift_vectors) {
    XorShift a(1);
    KC_CHECK_EQ(a.next(), 0x47e4ce4b896cdd1dull);
    KC_CHECK_EQ(a.next(), 0xabcfa6a8e079651dull);
    KC_CHECK_EQ(a.next(), 0xb9d10d8feb731f57ull);
    XorShift b(1);
    KC_CHECK_BITS_EQ(b.u(), 0x1.1f93392e25b36p-2);
    XorShift c(1);
    KC_CHECK_BITS_EQ(draw(c, 1), 0x1.18d5c5d710d13p+8);
    XorShift d(12345);
    KC_CHECK_EQ(d.next(), 0x9857fb32c9efb5e4ull);
}

KC_TEST(numstream_distributions) {
    // D0 is u, D1 is u * 1000, D2 is u * 2^(k-20) from two draws, D3 is a finite double from the bits of the next draw
    for (int dist = 0; dist <= 3; dist++) {
        XorShift r(7);
        for (int i = 0; i < 2000; i++) {
            const double x = draw(r, dist);
            CHECK(std::isfinite(x));
            if (dist == 0) CHECK(x >= 0.0 && x < 1.0);
            if (dist == 1) CHECK(x >= 0.0 && x < 1000.0);
            if (dist == 2) CHECK(x >= 0.0 && x < 1048576.0);
        }
    }
    XorShift r2(1), t(1);
    const double u = t.u();                              // D2 takes u from the first output of the seed and k from the second
    const int k = static_cast<int>(t.next() % 41);
    KC_CHECK_BITS_EQ(draw(r2, 2), std::ldexp(u, k - 20));
    // D3 skips nan and inf: the stream continues with the next output
    XorShift probe(99), r3(99);
    for (int i = 0; i < 200000; i++) {
        const uint64_t b = probe.next();
        double x;
        std::memcpy(&x, &b, sizeof x);
        if (std::isfinite(x)) { KC_CHECK_BITS_EQ(draw(r3, 3), x); }
        if (g_fail) break;
    }
    bool thrown = false;
    try { XorShift t(1); draw(t, 4); } catch (const std::invalid_argument&) { thrown = true; }
    CHECK(thrown);
}

KC_TEST(numstream_block_line_format) {
    const auto lines = stream_lines("pow2", "fma", 0, 1, 3000, 1000);
    KC_CHECK_EQ(lines.size(), 3u);
    for (size_t k = 0; k < lines.size(); k++) CHECK(is_hash_line(lines[k], std::to_string(k), "1000"));
    // a short last block, and distinct blocks hash differently
    const auto part = stream_lines("log", "sse2", 1, 5, 2500, 1000);
    KC_CHECK_EQ(part.size(), 3u);
    CHECK(is_hash_line(part[0], "0", "1000"));
    CHECK(is_hash_line(part[2], "2", "500"));
    CHECK(part[0] != part[1]);
    KC_CHECK_EQ(stream_lines("exp", "fma", 1, 5, 0, 1000).size(), 0u);
    // the block size changes the lines but not the data: the first block of a longer block equals nothing short, the single-block hash is stable
    KC_CHECK_EQ(stream_lines("pow", "fma", 2, 1, 1500, 1000), stream_lines("pow", "fma", 2, 1, 1500, 1000));
    CHECK(stream_lines("pow", "fma", 2, 1, 1500, 1000)[0] == stream_lines("pow", "fma", 2, 1, 1000, 1000)[0]);
}

KC_TEST(numstream_nan_canonical) {
    const double neg_nan = std::copysign(std::nan(""), -1.0);
    CHECK(std::signbit(neg_nan));
    KC_CHECK_EQ(canon_bits(neg_nan), 0x7ff8000000000000ull);
    KC_CHECK_EQ(canon_bits(std::nan("")), 0x7ff8000000000000ull);
    KC_CHECK_EQ(canon_bits(double_of_bits(0xfff8000000000123ull)), 0x7ff8000000000000ull);   // payload and sign are dropped
    KC_CHECK_EQ(canon_bits(INFINITY), 0x7ff0000000000000ull);                                  // everything else keeps its bits
    KC_CHECK_EQ(canon_bits(-0.0), 0x8000000000000000ull);
    // the block hash of a NaN result is the hash of the canonical eight bytes
    BlockHash bh;
    bh.add(canon_bits(neg_nan));
    const uint8_t canon[8] = {0, 0, 0, 0, 0, 0, 0xf8, 0x7f};
    KC_CHECK_EQ(bh.finish(), ph::kc::sha256_hex(canon, 8));
}

KC_TEST(numstream_pow2_overflow_is_ff) {
    ConfigGuard g;
    KC_CHECK_EQ(pow2_bits(1e200), 0xffffffffffffffffull);
    KC_CHECK_EQ(pow2_bits(-1e200), 0xffffffffffffffffull);
    KC_CHECK_EQ(pow2_bits(3.0), 0x4022000000000000ull);
    KC_CHECK_EQ(pow2_bits(INFINITY), 0x7ff0000000000000ull);   // a non-finite input is not an overflow
    KC_CHECK_EQ(pow2_bits(std::nan("")), 0x7ff8000000000000ull);
}

KC_TEST(numstream_variant_none_rules) {
    CHECK(variant_allowed("sum", "none"));
    CHECK(variant_allowed("round", "none"));
    CHECK(variant_allowed("pow", "fma"));
    CHECK(variant_allowed("pow", "sse2"));
    CHECK(variant_allowed("pow2", "fma"));
    CHECK(variant_allowed("exp", "sse2"));
    CHECK(variant_allowed("log", "fma"));
    CHECK(!variant_allowed("pow", "none"));
    CHECK(!variant_allowed("exp", "none"));
    CHECK(!variant_allowed("log", "none"));
    CHECK(!variant_allowed("pow2", "none"));
    CHECK(!variant_allowed("sum", "fma"));
    CHECK(!variant_allowed("round", "sse2"));
    CHECK(!variant_allowed("fmacheck", "none"));
    CHECK(!variant_allowed("nosuchfn", "fma"));
    // stream_lines enforces the same rules (the CLI turns the throw into exit 2 before it gets here)
    bool thrown = false;
    try { stream_lines("pow", "none", 0, 1, 10, 10); } catch (const std::invalid_argument&) { thrown = true; }
    CHECK(thrown);
    thrown = false;
    try { stream_lines("sum", "fma", 0, 1, 10, 10); } catch (const std::invalid_argument&) { thrown = true; }
    CHECK(thrown);
}

KC_TEST(numstream_stream_leaves_config_alone) {
    namespace pn = ph::kc::pynum;
    const pn::Config before = pn::config();
    stream_lines("pow2", "sse2", 2, 3, 100, 50);
    stream_lines("sum", "none", 3, 3, 100, 50);
    CHECK(pn::config().libm == before.libm && pn::config().sum == before.sum && pn::config().pow2_exact == before.pow2_exact);
}

KC_TEST(numstream_fmacheck) {
    KC_CHECK_EQ(fma_mismatches(20000), 0u);
}

KC_TEST(numstream_recorded_fixture) {
    const std::string path = kct::vector_dir() + "/num/recorded_fixture.jsonl";
    const auto rows = kct::read_jsonl(path);   // skips the test when the file is missing: the manifest check fails it in the gate
    CHECK(rows.size() >= 7);
    std::ifstream f(path);
    std::ostringstream out;
    recorded_lines(f, out);
    std::vector<std::string> res;
    std::istringstream is(out.str());
    for (std::string l; std::getline(is, l);) res.push_back(l);
    KC_CHECK_EQ(res.size(), rows.size());
    for (const auto& l : res) CHECK(is_hex16(l));
    // all seven kinds are present, and the first seven lines are the pinned inputs (CPython and libm agree on them by hand)
    std::vector<std::string> kinds;
    for (const auto& r : rows) kinds.push_back(r.at("fn").get<std::string>());
    for (const char* k : {"pow2", "pow3", "sum", "round", "log", "exp", "mathpow"}) {
        bool found = false;
        for (const auto& s : kinds) found = found || s == k;
        if (!found) { g_fail++; printf("FAIL %s:%d  fixture has no line of kind %s\n", __FILE__, __LINE__, k); }
    }
    const char* kinds7[7] = {"pow2", "pow3", "sum", "round", "log", "exp", "mathpow"};
    const char* want7[7] = {"4022000000000000", "4020000000000000", "4008000000000000", "4000000000000000",
                            "0000000000000000", "3ff0000000000000", "3ff0000000000000"};
    for (size_t i = 0; i < 7 && i < res.size(); i++) {
        KC_CHECK_EQ(kinds[i], kinds7[i]);
        KC_CHECK_EQ(res[i], want7[i]);
    }
}

KC_TEST(numstream_recorded_rules) {
    // inputs of the V3 line shape; the results follow the V2 rules (NaN canonical, an OverflowError of pow2 and pow3 is all ones) and, for
    // log, exp and mathpow, the libm value where CPython would raise
    const char* in =
        "{\"site\":\"t:1\",\"fn\":\"pow2\",\"x\":\"0x1.0000000000000p+700\"}\n"      // overflow
        "{\"site\":\"t:2\",\"fn\":\"pow3\",\"x\":\"-0x1.0000000000000p+1\"}\n"       // -8.0
        "{\"site\":\"t:3\",\"fn\":\"pow3\",\"x\":\"0x1.0000000000000p+400\"}\n"      // overflow
        "{\"site\":\"t:4\",\"fn\":\"log\",\"x\":\"-0x1.0000000000000p+0\"}\n"        // nan
        "{\"site\":\"t:5\",\"fn\":\"log\",\"x\":\"0x0.0p+0\"}\n"                      // -inf
        "{\"site\":\"t:6\",\"fn\":\"exp\",\"x\":\"0x1.f400000000000p+9\"}\n"         // exp(1000) = inf
        "{\"site\":\"t:7\",\"fn\":\"mathpow\",\"x\":\"-0x1.0000000000000p+3\"}\n"    // nan
        "{\"site\":\"t:8\",\"fn\":\"sum\",\"xs\":[\"-0x0.0p+0\"]}\n"                  // 0 + -0.0 is +0.0
        "\n# a comment\n"
        "{\"site\":\"t:9\",\"fn\":\"round\",\"x\":\"0x1.4000000000000p+1\",\"n\":0}\n";   // 2.5 -> 2.0
    std::istringstream is(in);
    std::ostringstream out;
    recorded_lines(is, out);
    KC_CHECK_EQ(out.str(),
                std::string("ffffffffffffffff\nc020000000000000\nffffffffffffffff\n7ff8000000000000\nfff0000000000000\n7ff0000000000000\n"
                            "7ff8000000000000\n0000000000000000\n4000000000000000\n"));
    std::istringstream bad("{\"site\":\"t:1\",\"fn\":\"nosuch\",\"x\":\"0x1.0p+0\"}\n");
    std::ostringstream o2;
    bool thrown = false;
    try { recorded_lines(bad, o2); } catch (const std::runtime_error&) { thrown = true; }
    CHECK(thrown);
}

KC_TEST(numstream_reference_hashes) {
    // Block hashes of 3 blocks of 1000 results made by the reference sides (CPython 3.12.3 for pow2 (x**2, glibc 2.39), sum and round;
    // kc_libm_ref under glibc 2.39 for pow, exp and log; gen_streams.py pow2cpy|sum|round and run_ref.sh stream in noble)
    struct { const char* fn; const char* variant; int dist; uint64_t seed; const char* h[3]; } t[] = {
        {"pow2", "fma", 0, 1, {"9493461f532566db457db5f02659c89695a69ffca86a1f5aee20c6a72d2b0227", "b6f33b6f19caf60e55da4ccd01488c074ecd17ac62b9f92b4d88588f47198312", "d036902a47c8c8305b83b83d3ead4356272b18bf345405d25d2d50acc40d5555"}},
        {"sum", "none", 1, 1, {"8e8b91b08851b00f15fd383218394d59dd3efbf8ffb09e4832a8fb927aaeda02", "afdfc013092f464175c6d81444b07bc03ff9f20b3588f3696485d9ba6337dc5f", "ecffef6e86229ccdec5ddda11cc9c4ba48e19c2c9ba5d0732f2caabb853b2942"}},
        {"round", "none", 1, 1, {"1e89f855b6fadc1103cd20a16e118525ca1dad08ca29b2aefaddb1a793cc2a96", "f79075742e9567788af88f8199a85749c56f98b7cbc11564df476ecc2f8e180b", "d975f49aa413492fac337c84bd13e2cbb54d267c2eec6c4576a46a356d21ce6f"}},
        {"pow", "fma", 2, 1, {"b9201eedc2790b5059748e262321dae2255319670e766d99e24c4b6950ba7f98", "95de75e4faf51b84ca8324dae11f9bf915e9b74b293361cd17dcd2f848d0e15f", "c9779a69d6bad6217362124ed109bfb23ace0f9ccb50fb15dd6551383ceb0728"}},
        {"exp", "sse2", 1, 1, {"d459a51327e20f3c2b7957590d217354d7f8aab1713248822d593e89b8b83fc0", "13c7cdcc63a04c384e46bf9460e3ce696074cc6a75dce3b1a0af3c5358358a67", "47931a3190cdc3c553b5f2dd74e44c0bf972e56c109b1f806547169506ea3fd9"}},
        {"log", "sse2", 3, 1, {"86f5d37d0a973d5e4f2402a4ea4fe9a1c1f8ad1c6c311d521f153acbcee17ec4", "1ffed7ea4d5c4cbdd50d79a12de58cc723c7e2d6c84d04eeb4eedb8d70898bff", "a168b594d2eb72fa9e179273a4e0e40ad6cbd3af3f093cf3be9939b00e976bad"}}};
    for (auto& c : t) {
        const auto lines = stream_lines(c.fn, c.variant, c.dist, c.seed, 3000, 1000);
        KC_CHECK_EQ(lines.size(), 3u);
        for (size_t k = 0; k < lines.size() && k < 3; k++)
            KC_CHECK_EQ(lines[k], std::to_string(k) + "\t1000\t" + c.h[k]);
    }
}

KC_TEST(numstream_recorded_sse2) {
    // --variant sse2 prints the sse2 libm value of log, exp and mathpow lines (compared here with the raw kc_*_sse2 functions on inputs CPython
    // accepts) and refuses every other kind, because CPython's own pow, sum and round have no sse2 variant; the default is the fma variant
    const double xs[] = {0x1.8p+1, 0x1.0p-3, 0x1.23456789abcdep+4, 0x1.fp+9};
    std::string in;
    std::string want;
    auto hex16 = [](double d) { char b[24]; std::snprintf(b, sizeof b, "%016llx\n", static_cast<unsigned long long>(canon_bits(d))); return std::string(b); };
    for (double x : xs) {
        char h[64];
        std::snprintf(h, sizeof h, "%a", x);
        const std::string hx = h;   // C hex float: parse_hex accepts it
        in += "{\"site\":\"t:1\",\"fn\":\"log\",\"x\":\"" + hx + "\"}\n";
        want += hex16(kc_log_sse2(x));
        in += "{\"site\":\"t:2\",\"fn\":\"exp\",\"x\":\"" + hx + "\"}\n";
        want += hex16(kc_exp_sse2(x));
        in += "{\"site\":\"t:3\",\"fn\":\"mathpow\",\"x\":\"" + hx + "\"}\n";
        want += hex16(kc_pow_sse2(x, 1.0 / 3.0));
    }
    std::istringstream is(in);
    std::ostringstream out;
    recorded_lines(is, out, "sse2");
    KC_CHECK_EQ(out.str(), want);
    std::istringstream is2(in);
    std::ostringstream o_default, o_fma;
    recorded_lines(is2, o_default);
    std::istringstream is3(in);
    recorded_lines(is3, o_fma, "fma");
    KC_CHECK_EQ(o_default.str(), o_fma.str());
    // a non-libm kind and an unknown variant are refused
    std::istringstream bad("{\"site\":\"t:1\",\"fn\":\"pow2\",\"x\":\"0x1.0p+1\"}\n");
    std::ostringstream o2;
    bool thrown = false;
    try { recorded_lines(bad, o2, "sse2"); } catch (const std::runtime_error&) { thrown = true; }
    CHECK(thrown);
    std::istringstream empty("");
    bool thrown2 = false;
    try { recorded_lines(empty, o2, "none"); } catch (const std::runtime_error&) { thrown2 = true; }
    CHECK(thrown2);
}

KC_TEST(numstream_recorded_int_sqrt_angle) {   // int(10.5), int(-7), int(-3.0), sqrt(4), sqrt(-1) = canonical NaN, degrees(pi) = 180.0, radians(180.0) = pi
    std::ifstream f(kct::vector_dir() + "/num/recorded_fixture_ext.jsonl");  std::ostringstream out;  recorded_lines(f, out);
    KC_CHECK_EQ(out.str(), std::string("000000000000000a\nfffffffffffffff9\nfffffffffffffffd\n4000000000000000\n7ff8000000000000\n4066800000000000\n400921fb54442d18\n"));
    for (const char* bad : {"{\"site\":\"t:1\",\"fn\":\"int\",\"x\":\"inf\"}\n", "{\"site\":\"t:1\",\"fn\":\"int\",\"x\":\"0x1.0000000000000p+63\"}\n", "{\"site\":\"t:1\",\"fn\":\"nosuch\",\"x\":1}\n"}) {
        std::istringstream is(bad);  std::ostringstream o;  bool thrown = false;
        try { recorded_lines(is, o); } catch (const std::runtime_error&) { thrown = true; }
        CHECK(thrown); }
}

KC_TEST(numstream_angle_reference_hashes) {
    // Block hashes of 3 blocks of 1000 results of math.degrees(x) and math.radians(x), one D1 draw x per input, seed 1, made by CPython 3.12.3
    // (gen_streams.py degrees|radians --dist D1 --seed 1 --n 3000 --block 1000 --variant none in noble)
    struct { const char* fn; const char* h[3]; } t[] = {
        {"degrees", {"f6b0d4b5017e0d3233ce2f693f426532a081aaab7c25bdbe49d8413f6782a93a", "e3e067cd10a30d0eb0f0b36bd36bff8b38311ba060d1492280beb46e233c2574", "00bd0944c41210c3221015b6aaec51f73f2317a420866f8cf684202e6d54fea8"}},
        {"radians", {"ecdb43ae9ad27495661d9140c3053fc777dfd7e9812f6182fca866b721c7ff50", "26fcba27ee118439c15baf62714b7e0c1cb3d6b717ad6515776c0789b2e5c1df", "4299d3bb88a72fccb695e0031955726747e951d76a80ebf108636df12cf29235"}}};
    CHECK(variant_allowed("degrees", "none") && variant_allowed("radians", "none") && !variant_allowed("degrees", "fma"));
    for (auto& c : t) {
        const auto lines = stream_lines(c.fn, "none", 1, 1, 3000, 1000);
        KC_CHECK_EQ(lines.size(), 3u);
        for (size_t k = 0; k < lines.size() && k < 3; k++)
            KC_CHECK_EQ(lines[k], std::to_string(k) + "\t1000\t" + c.h[k]);
    }
}

KC_TEST(pynum_trig_stream_rules) {
    // plan 3 NU.9: tan and acos take fma and sse2, never none; the acos input rule (NU.7) keeps every draw inside [-1, 1] and gives both signs
    CHECK(variant_allowed("tan", "fma") && variant_allowed("tan", "sse2") && variant_allowed("acos", "fma") && variant_allowed("acos", "sse2"));
    CHECK(!variant_allowed("tan", "none") && !variant_allowed("acos", "none"));
    for (int dist = 0; dist <= 3; dist++) {
        XorShift r(5);
        int outside = 0, neg = 0, pos = 0;
        for (int i = 0; i < 20000; i++) {
            const double x = acos_arg(r, dist);
            if (!(x >= -1.0 && x <= 1.0)) outside++;
            if (x < 0.0) neg++;
            if (x > 0.0) pos++;
        }
        CHECK(outside == 0 && neg > 0 && pos > 0);
        if (outside != 0 || neg == 0 || pos == 0) printf("    acos_arg dist %d: %d of 20000 draws outside [-1, 1], %d negative, %d positive\n", dist, outside, neg, pos);
    }
}

KC_TEST(pynum_trig_stream_reference_hashes) {
    // Block hashes of 3 blocks of 1000 results made by kc_libm_ref under glibc 2.39 with the named variant selected (run_ref.sh stream --fn tan
    // --dist D3 and --fn acos --dist D2, --variant sse2|fma --seed 1 --n 3000 --block 1000 in noble); tan fma: NU.10, acos fma: NU.11. The two
    // variants of glibc tan rarely differ (NU.7's scan kept 300 differing inputs out of 27,500,000 draws), and on these 3000 D3 inputs they
    // do not: the tan fma hashes equal the tan sse2 hashes. The acos variants differ on these 3000 D2 inputs in the third block only
    struct { const char* fn; const char* variant; int dist; uint64_t seed; const char* h[3]; } t[] = {
        {"tan", "sse2", 3, 1, {"4a8da7b2fc8c17ab11e36ef86e6fcefaf28d38ec278834bfdf6f5851d82ff205", "cd7ee2400a66215ff93c9d1a96d0d180f96cdcca2a91c106657812dcc0773b1c", "17f474239be4a34ed218fd1502ef2d8d2ed4e8c051244d30565c7315bb7797ec"}},
        {"tan", "fma", 3, 1, {"4a8da7b2fc8c17ab11e36ef86e6fcefaf28d38ec278834bfdf6f5851d82ff205", "cd7ee2400a66215ff93c9d1a96d0d180f96cdcca2a91c106657812dcc0773b1c", "17f474239be4a34ed218fd1502ef2d8d2ed4e8c051244d30565c7315bb7797ec"}},
        {"acos", "sse2", 2, 1, {"474e8d744ed9d04081ae0e40021bd5a18ae6f08014e4bf469882596c1828eb6c", "9c8e4fa799c4d463d8ba1da9a6e21fc6a853a3376d9bc49c46e0bdf62b3a6820", "08ad83dbe08472fb2137fd4cfdcb2930cfc14d627929d25caf95c317a3519b07"}},
        {"acos", "fma", 2, 1, {"474e8d744ed9d04081ae0e40021bd5a18ae6f08014e4bf469882596c1828eb6c", "9c8e4fa799c4d463d8ba1da9a6e21fc6a853a3376d9bc49c46e0bdf62b3a6820", "3160576f2868c222f41636190417d9deedac621861f351003421d7d642ae7fb4"}}};
    for (auto& c : t) {
        const auto lines = stream_lines(c.fn, c.variant, c.dist, c.seed, 3000, 1000);
        KC_CHECK_EQ(lines.size(), 3u);
        for (size_t k = 0; k < lines.size() && k < 3; k++)
            KC_CHECK_EQ(lines[k], std::to_string(k) + "\t1000\t" + c.h[k]);
    }
}

KC_TEST(pynum_trig_recorded) {
    // plan 3 NU.12: the recorded kinds tan and acos print py_tan(x) and py_acos(x) with the libm of the variant and, where CPython raises (tan of an
    // infinity, acos outside [-1, 1]), the raw kc_<fn>_<variant> value, here the canonical NaN (as log); both variants take them, fma is the default
    const std::string in =
        "{\"site\":\"t:1\",\"fn\":\"tan\",\"x\":\"0x0.0p+0\"}\n"
        "{\"site\":\"t:2\",\"fn\":\"tan\",\"x\":\"inf\"}\n"
        "{\"site\":\"t:3\",\"fn\":\"acos\",\"x\":\"0x1.0p+0\"}\n"
        "{\"site\":\"t:4\",\"fn\":\"acos\",\"x\":\"0x1.0p+1\"}\n"
        "{\"site\":\"t:5\",\"fn\":\"tan\",\"x\":\"0x1.0p+0\"}\n";
    auto hex16 = [](double d) { char b[24]; std::snprintf(b, sizeof b, "%016llx\n", static_cast<unsigned long long>(canon_bits(d))); return std::string(b); };
    const std::string head = "0000000000000000\n7ff8000000000000\n0000000000000000\n7ff8000000000000\n";
    std::istringstream is_fma(in), is_sse2(in), is_default(in);
    std::ostringstream o_fma, o_sse2, o_default;
    recorded_lines(is_fma, o_fma, "fma");
    recorded_lines(is_sse2, o_sse2, "sse2");
    recorded_lines(is_default, o_default);
    KC_CHECK_EQ(o_fma.str(), head + hex16(kc_tan_fma(1.0)));
    KC_CHECK_EQ(o_sse2.str(), head + hex16(kc_tan_sse2(1.0)));
    KC_CHECK_EQ(o_default.str(), o_fma.str());
}
