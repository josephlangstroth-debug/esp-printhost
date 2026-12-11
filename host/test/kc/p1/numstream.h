// SPDX-License-Identifier: GPL-3.0-only
// The stream-hash machinery of the numerics sweeps (contract 4.7, V2 and V3), shared by the CLI kc_num_stream (num_stream_main.cpp) and the unit
// tests (test_numstream.cpp). Header-only so the tests and the tool run the same code.
//
// V2: input generator xorshift64* and distributions D0..D3; for every input one result; a block hash is the SHA-256 of the 8-byte little-endian
// bit patterns of `block` consecutive results, printed as "<block-index>\t<count>\t<sha256 hex>" (index from 0, the last block may be short).
// Rules fixed by P1 (identical in gen_streams.py and kc_libm_ref.c): a NaN result is hashed as 0x7ff8000000000000; pow2 of a finite input with an
// infinite result (CPython raises OverflowError) is hashed as eight 0xff bytes; a `sum` list has 2 + next()%3 terms, each term one draw of the
// distribution, then one more next() whose low two bits 0 turn the last term into -first; `round` draws x, then n = next()%6; two-argument `pow`
// draws x, then y = 0.5 + u*3.0 from the next draw. Plan 3 (num, NU.4): `degrees` and `radians` (variant none) draw one x per input and hash
// py_degrees(x) and py_radians(x) (CPython's math.degrees(x) is x * (180.0 / math.pi), math.radians(x) is x * (math.pi / 180.0)). Plan 3 (num,
// NU.9): `tan` and `acos` (variants fma and sse2) hash the raw kc_tan_<variant> and kc_acos_<variant> result; tan draws x = draw(dist), acos
// draws x = acos_arg(dist), the acos input rule of NU.7 (contract Changes 52). fma is the FMA twin of glibc's -mfma object (kc_tan_fma of
// NU.10, kc_acos_fma of NU.11), sse2 the vendored glibc source built without fused operations (NU.8).
//
// V3 (recorded inputs): one output line per input line, the 16 lowercase hex digits of the result's bit pattern (same NaN and overflow rules,
// pow3 overflows like pow2). log, exp and mathpow print the libm result of the chosen variant (fma, the default, is what glibc returns on an FMA CPU; sse2
// takes only these three kinds and the tan and acos of NU.12) also where CPython would raise:
// the C++ side calls py_log / py_exp / py_math_pow first and falls back to the raw libm function when they throw PyError.
// Plan 3 (num, NU.3) adds four kinds whose x is a hex-float string or a JSON integer: int prints the two's-complement int64 of int(x) (a JSON
// integer as itself, a string through py_int), and a value outside int64, a NaN or an infinity is an error (gen_streams.py exits 3); sqrt prints
// py_sqrt(x) and, where CPython raises, the NaN of the raw square root; degrees and radians print py_degrees(x) and py_radians(x). sse2 refuses them.
// Plan 3 (num, NU.12) adds tan and acos (x as for int): py_tan(x) and py_acos(x) with the libm of the variant and, where CPython raises (tan of an
// infinity, acos outside [-1, 1]), the raw kc_tan_<variant> or kc_acos_<variant> value, as log does; sse2 takes them too (the five libm kinds).
#pragma once
#include <ph/kc/kc_libm.h>
#include <ph/kc/pynum.h>
#include <ph/kc/sha256.h>
#include <nlohmann/json.hpp>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace p1 {

// xorshift64*: s ^= s >> 12; s ^= s << 25; s ^= s >> 27; out = s * 0x2545F4914F6CDD1D (mod 2^64)
struct XorShift {
    uint64_t s;
    explicit XorShift(uint64_t seed) : s(seed) {}
    uint64_t next() {
        s ^= s >> 12;
        s ^= s << 25;
        s ^= s >> 27;
        return s * 0x2545F4914F6CDD1Dull;
    }
    double u() { return static_cast<double>(next() >> 11) * 0x1p-53; }   // exact
};

// D0: u; D1: u * 1000; D2: u * 2^(k-20) with k = next() % 41; D3: the bit pattern of the next output, skipped when nan or inf
inline double draw(XorShift& r, int dist) {
    switch (dist) {
        case 0: return r.u();
        case 1: return r.u() * 1000.0;
        case 2: {
            const double u = r.u();
            const int k = static_cast<int>(r.next() % 41);
            return std::ldexp(u, k - 20);   // exact
        }
        case 3:
            for (;;) {
                const uint64_t b = r.next();
                double x;
                std::memcpy(&x, &b, sizeof x);
                if (std::isfinite(x)) return x;
            }
        default: throw std::invalid_argument("distribution must be 0..3");
    }
}

// the acos input rule (plan 3 NU.7, written identically in kc_libm_ref.c and gen_vectors.py): x = draw(dist); an x with |x| > 1 becomes its
// frexp mantissa (same sign, magnitude in [0.5, 1)); then one more next() whose low bit 1 negates x
inline double acos_arg(XorShift& r, int dist) {
    double x = draw(r, dist);
    if (std::fabs(x) > 1.0) {
        int e;
        x = std::frexp(x, &e);
    }
    if (r.next() & 1) x = -x;
    return x;
}

// CLI grammar: sum, round, degrees and radians only with variant "none", pow exp log pow2 tan acos only with "fma" or "sse2"
inline bool variant_allowed(const std::string& fn, const std::string& variant) {
    if (fn == "sum" || fn == "round" || fn == "degrees" || fn == "radians") return variant == "none";
    if (fn == "pow" || fn == "exp" || fn == "log" || fn == "pow2" || fn == "tan" || fn == "acos") return variant == "fma" || variant == "sse2";
    return false;
}

inline uint64_t bits_of_double(double d) { uint64_t u; std::memcpy(&u, &d, sizeof u); return u; }
inline double double_of_bits(uint64_t u) { double d; std::memcpy(&d, &u, sizeof d); return d; }
inline double parse_hex(const std::string& s) { return std::strtod(s.c_str(), nullptr); }   // hex float, "inf", "-inf", "nan"

// the bit pattern that is hashed or printed for a result: every NaN is the same
inline uint64_t canon_bits(double r) { return std::isnan(r) ? 0x7ff8000000000000ull : bits_of_double(r); }

// restores pynum's process-global configuration at scope exit
struct ConfigGuard {
    ph::kc::pynum::Config saved = ph::kc::pynum::config();
    ~ConfigGuard() { ph::kc::pynum::config() = saved; }
};

// x**2 as the pynum core computes it under the current config; an OverflowError (finite x, infinite result) is eight 0xff bytes
inline uint64_t pow2_bits(double x) {
    try {
        return canon_bits(ph::kc::pynum::py_pow2(x));
    } catch (const ph::kc::pynum::PyError& e) {
        if (e.kind() == ph::kc::pynum::PyError::Kind::Overflow) return ~0ull;
        throw;
    }
}

// the SHA-256 of the little-endian bit patterns added so far
class BlockHash {
public:
    void add(uint64_t bits) {
        for (int i = 0; i < 8; i++) buf_[fill_ + i] = static_cast<uint8_t>(bits >> (8 * i));
        fill_ += 8;
        count_++;
        if (fill_ == sizeof buf_) flush();
    }
    uint64_t count() const { return count_; }
    // hex digest of the block; the hasher starts the next block
    std::string finish() {
        flush();
        uint8_t d[32];
        h_.final(d);
        h_ = ph::kc::Sha256();
        count_ = 0;
        static const char hex[] = "0123456789abcdef";
        std::string r(64, '0');
        for (int i = 0; i < 32; i++) { r[2 * i] = hex[d[i] >> 4]; r[2 * i + 1] = hex[d[i] & 15]; }
        return r;
    }

private:
    void flush() { h_.update(buf_, fill_); fill_ = 0; }
    ph::kc::Sha256 h_;
    uint8_t buf_[8 * 512];
    size_t fill_ = 0;
    uint64_t count_ = 0;
};

// The block lines of one stream: fn pow|exp|log|pow2|tan|acos|sum|round|degrees|radians, variant fma|sse2|none, dist 0..3. pow, exp, log, tan
// and acos hash the raw kc_*_<variant> libm result (acos of acos_arg); pow2, sum, round, degrees and radians go through pynum (pow2 with the libm
// of the variant). Throws std::invalid_argument for a combination the CLI rejects (variant_allowed), seed 0, block 0 or an unknown fn.
inline std::vector<std::string> stream_lines(const std::string& fn, const std::string& variant, int dist, uint64_t seed, uint64_t n, uint64_t block) {
    namespace pn = ph::kc::pynum;
    if (!variant_allowed(fn, variant)) throw std::invalid_argument("variant '" + variant + "' is not allowed for fn '" + fn + "'");
    if (seed == 0) throw std::invalid_argument("seed must not be 0");
    if (block == 0) throw std::invalid_argument("block must not be 0");
    if (dist < 0 || dist > 3) throw std::invalid_argument("distribution must be 0..3");
    ConfigGuard guard;
    pn::config().libm = variant == "sse2" ? pn::LibmVariant::Sse2 : pn::LibmVariant::Fma;
    pn::config().sum = pn::SumMode::Neumaier312;
    pn::config().pow2_exact = true;
    const bool fma = variant == "fma";
    XorShift rng(seed);
    BlockHash bh;
    std::vector<std::string> lines;
    std::vector<double> terms;
    auto flush = [&]() {
        if (bh.count() == 0) return;
        const uint64_t idx = lines.size(), cnt = bh.count();
        lines.push_back(std::to_string(idx) + "\t" + std::to_string(cnt) + "\t" + bh.finish());
    };
    for (uint64_t i = 0; i < n; i++) {
        uint64_t bits;
        if (fn == "pow") {
            const double x = draw(rng, dist);
            const double y = 0.5 + rng.u() * 3.0;
            bits = canon_bits(fma ? kc_pow_fma(x, y) : kc_pow_sse2(x, y));
        } else if (fn == "exp") {
            const double x = draw(rng, dist);
            bits = canon_bits(fma ? kc_exp_fma(x) : kc_exp_sse2(x));
        } else if (fn == "log") {
            const double x = draw(rng, dist);
            bits = canon_bits(fma ? kc_log_fma(x) : kc_log_sse2(x));
        } else if (fn == "tan") {
            const double x = draw(rng, dist);
            bits = canon_bits(fma ? kc_tan_fma(x) : kc_tan_sse2(x));
        } else if (fn == "acos") {
            const double x = acos_arg(rng, dist);
            bits = canon_bits(fma ? kc_acos_fma(x) : kc_acos_sse2(x));
        } else if (fn == "pow2") {
            bits = pow2_bits(draw(rng, dist));
        } else if (fn == "sum") {
            const size_t len = 2 + static_cast<size_t>(rng.next() % 3);
            terms.clear();
            for (size_t k = 0; k < len; k++) terms.push_back(draw(rng, dist));
            if ((rng.next() & 3) == 0) terms.back() = -terms.front();
            bits = canon_bits(pn::py_sum(terms.data(), terms.size(), pn::SumMode::Neumaier312));
        } else if (fn == "degrees") {
            bits = canon_bits(pn::py_degrees(draw(rng, dist)));
        } else if (fn == "radians") {
            bits = canon_bits(pn::py_radians(draw(rng, dist)));
        } else {   // round
            const double x = draw(rng, dist);
            const int nd = static_cast<int>(rng.next() % 6);
            bits = canon_bits(pn::py_round(x, nd));
        }
        bh.add(bits);
        if (bh.count() == block) flush();
    }
    flush();
    return lines;
}

// kc_fma against the node's std::fma on 3 fma of D1, D2 and D3 draws per input; returns the number of results that differ by bit pattern
// (any NaN equals any NaN)
inline uint64_t fma_mismatches(uint64_t n, uint64_t seed = 1) {
    XorShift rng(seed);
    uint64_t bad = 0;
    for (uint64_t i = 0; i < n; i++) {
        for (int dist = 1; dist <= 3; dist++) {
            const double a = draw(rng, dist), b = draw(rng, dist), c = draw(rng, dist);
            const double mine = kc_fma(a, b, c), node = std::fma(a, b, c);
            if (bits_of_double(mine) != bits_of_double(node) && !(std::isnan(mine) && std::isnan(node))) bad++;
        }
    }
    return bad;
}

// the x of a V3 record of the kinds int, sqrt, degrees and radians (variants.py _enc): a JSON integer converted to a real number, or a hex-float
// string; anything else is an error
inline double rec_x(const nlohmann::json& x) {
    if (x.is_number_unsigned()) return static_cast<double>(x.get<uint64_t>());
    if (x.is_number_integer()) return static_cast<double>(x.get<int64_t>());
    if (x.is_string()) return parse_hex(x.get<std::string>());
    throw std::runtime_error("x must be a hex-float string or a JSON integer");
}

// V3: one 16-hex-digit line per input line of `in` (blank lines and lines starting with '#' are skipped), written to `out`. Throws
// std::runtime_error for an unknown kind, a malformed line or a pynum error the rules above do not cover.
inline void recorded_lines(std::istream& in, std::ostream& out, const std::string& variant = "fma") {
    namespace pn = ph::kc::pynum;
    ConfigGuard guard;
    if (variant != "fma" && variant != "sse2") throw std::runtime_error("recorded: variant must be fma or sse2");
    const bool sse2 = variant == "sse2";   // sse2 runs only the libm kinds log, exp, mathpow, tan and acos (CPython has no sse2 pow, sum or round)
    pn::config().libm = sse2 ? pn::LibmVariant::Sse2 : pn::LibmVariant::Fma;
    pn::config().sum = pn::SumMode::Neumaier312;
    pn::config().pow2_exact = true;
    const double third = 1.0 / 3.0;
    std::string text;
    size_t lineno = 0;
    while (std::getline(in, text)) {
        lineno++;
        if (!text.empty() && text.back() == '\r') text.pop_back();
        const size_t first = text.find_first_not_of(" \t");
        if (first == std::string::npos || text[first] == '#') continue;
        try {
            const nlohmann::json j = nlohmann::json::parse(text);
            const std::string fn = j.at("fn").get<std::string>();
            if (sse2 && fn != "log" && fn != "exp" && fn != "mathpow" && fn != "tan" && fn != "acos")
                throw std::runtime_error("variant sse2 takes only log, exp, mathpow, tan and acos lines, not '" + fn + "'");
            uint64_t bits;
            if (fn == "pow2") {
                bits = pow2_bits(parse_hex(j.at("x").get<std::string>()));
            } else if (fn == "pow3") {
                const double x = parse_hex(j.at("x").get<std::string>());
                try {
                    bits = canon_bits(pn::py_pow(x, 3.0));
                } catch (const pn::PyError& e) {
                    if (e.kind() != pn::PyError::Kind::Overflow) throw;
                    bits = ~0ull;
                }
            } else if (fn == "sum") {
                std::vector<double> xs;
                for (const auto& e : j.at("xs")) xs.push_back(parse_hex(e.get<std::string>()));
                bits = canon_bits(pn::py_sum(xs.data(), xs.size(), pn::SumMode::Neumaier312));
            } else if (fn == "round") {
                bits = canon_bits(pn::py_round(parse_hex(j.at("x").get<std::string>()), j.at("n").get<int>()));
            } else if (fn == "log") {
                const double x = parse_hex(j.at("x").get<std::string>());
                try { bits = canon_bits(pn::py_log(x)); } catch (const pn::PyError&) { bits = canon_bits(sse2 ? kc_log_sse2(x) : kc_log_fma(x)); }
            } else if (fn == "exp") {
                const double x = parse_hex(j.at("x").get<std::string>());
                try { bits = canon_bits(pn::py_exp(x)); } catch (const pn::PyError&) { bits = canon_bits(sse2 ? kc_exp_sse2(x) : kc_exp_fma(x)); }
            } else if (fn == "mathpow") {   // math.pow(x, 1/3)
                const double x = parse_hex(j.at("x").get<std::string>());
                try { bits = canon_bits(pn::py_math_pow(x, third)); } catch (const pn::PyError&) { bits = canon_bits(sse2 ? kc_pow_sse2(x, third) : kc_pow_fma(x, third)); }
            } else if (fn == "int") {   // int(x): a JSON integer prints as itself; a value outside int64, a NaN or an infinity is an error
                const nlohmann::json& x = j.at("x");
                int64_t v;
                if (x.is_number_unsigned()) {
                    const uint64_t u = x.get<uint64_t>();
                    if (u > static_cast<uint64_t>(INT64_MAX)) throw std::runtime_error("int: result outside int64");
                    v = static_cast<int64_t>(u);
                } else if (x.is_number_integer()) {
                    v = x.get<int64_t>();
                } else {
                    v = pn::py_int(rec_x(x));
                }
                bits = static_cast<uint64_t>(v);
            } else if (fn == "sqrt") {
                const double x = rec_x(j.at("x"));
                try { bits = canon_bits(pn::py_sqrt(x)); } catch (const pn::PyError&) { bits = canon_bits(std::sqrt(x)); }
            } else if (fn == "tan") {   // plan 3 NU.12: py_tan, the raw kc_tan_<variant> value where CPython raises (an infinity)
                const double x = rec_x(j.at("x"));
                try { bits = canon_bits(pn::py_tan(x)); } catch (const pn::PyError&) { bits = canon_bits(sse2 ? kc_tan_sse2(x) : kc_tan_fma(x)); }
            } else if (fn == "acos") {   // py_acos, the raw kc_acos_<variant> value where CPython raises (outside [-1, 1])
                const double x = rec_x(j.at("x"));
                try { bits = canon_bits(pn::py_acos(x)); } catch (const pn::PyError&) { bits = canon_bits(sse2 ? kc_acos_sse2(x) : kc_acos_fma(x)); }
            } else if (fn == "degrees") {
                bits = canon_bits(pn::py_degrees(rec_x(j.at("x"))));
            } else if (fn == "radians") {
                bits = canon_bits(pn::py_radians(rec_x(j.at("x"))));
            } else {
                throw std::runtime_error("unknown kind '" + fn + "'");
            }
            char b[24];
            std::snprintf(b, sizeof b, "%016llx\n", static_cast<unsigned long long>(bits));
            out << b;
        } catch (const std::exception& e) {
            throw std::runtime_error("recorded line " + std::to_string(lineno) + ": " + e.what());
        }
    }
}

}  // namespace p1
