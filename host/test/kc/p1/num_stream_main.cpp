// SPDX-License-Identifier: GPL-3.0-only
// kc_num_stream: the C++ side of the numerics sweeps (contract 4.7 and 5.3).
//
//   kc_num_stream --fn pow|exp|log|pow2|tan|acos|sum|round|degrees|radians --variant fma|sse2|none --dist D0..D3 --seed S --n N [--block B=1000000]
//       prints one "<block-index>\t<count>\t<sha256>" line per block of B results (numstream.h describes the stream)
//   kc_num_stream --fn fmacheck --n N [--seed S=1]       prints "fmacheck n=<n> mismatches=<m>" (kc_fma against the node's std::fma)
//   kc_num_stream --recorded <jsonl> [--variant fma|sse2]  one 16-hex-digit result per recorded V3 line (sse2: only log, exp, mathpow, tan and acos lines)
// Exit 0; 2 usage (also a variant the function does not take: pow exp log pow2 tan acos need fma or sse2, sum round degrees radians need none); 3 an
// input the stream or the recorded file cannot be evaluated (message on stderr).
#include "numstream.h"
#include <fstream>
#include <map>

namespace {
int usage(const char* why) {
    if (why) std::fprintf(stderr, "kc_num_stream: %s\n", why);
    std::fprintf(stderr,
                 "usage: kc_num_stream --fn pow|exp|log|pow2|tan|acos|sum|round|degrees|radians --variant fma|sse2|none --dist D0..D3 --seed S --n N [--block B]\n"
                 "       kc_num_stream --fn fmacheck --n N [--seed S]\n"
                 "       kc_num_stream --recorded <jsonl> [--variant fma|sse2]\n");
    return 2;
}

bool parse_u64(const std::string& s, uint64_t& out) {
    if (s.empty() || s[0] == '-') return false;
    char* end = nullptr;
    out = std::strtoull(s.c_str(), &end, 10);
    return *end == '\0';
}
}  // namespace

int main(int argc, char** argv) {
    std::map<std::string, std::string> opt;
    for (int i = 1; i < argc; i += 2) {
        const std::string k = argv[i];
        if ((k != "--fn" && k != "--variant" && k != "--dist" && k != "--seed" && k != "--n" && k != "--block" && k != "--recorded") || i + 1 >= argc)
            return usage(("bad argument: " + k).c_str());
        opt[k] = argv[i + 1];
    }
    if (opt.count("--recorded")) {
        if (opt.size() != 1 + opt.count("--variant")) return usage("--recorded takes no other option than --variant");
        const std::string rv = opt.count("--variant") ? opt["--variant"] : "fma";
        if (rv != "fma" && rv != "sse2") return usage("--recorded takes --variant fma or sse2");
        std::ifstream in(opt["--recorded"]);
        if (!in) return usage(("cannot open " + opt["--recorded"]).c_str());
        try {
            p1::recorded_lines(in, std::cout, rv);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "kc_num_stream: %s\n", e.what());
            return 3;
        }
        return 0;
    }
    if (!opt.count("--fn")) return usage("--fn is required");
    const std::string fn = opt["--fn"];
    uint64_t n = 0, seed = 1, block = 1000000;
    if (!opt.count("--n") || !parse_u64(opt["--n"], n)) return usage("--n N is required (a non-negative integer)");
    if (opt.count("--seed") && (!parse_u64(opt["--seed"], seed) || seed == 0)) return usage("--seed must be a nonzero integer");
    if (opt.count("--block") && (!parse_u64(opt["--block"], block) || block == 0)) return usage("--block must be a positive integer");
    if (fn == "fmacheck") {
        std::printf("fmacheck n=%llu mismatches=%llu\n", static_cast<unsigned long long>(n), static_cast<unsigned long long>(p1::fma_mismatches(n, seed)));
        return 0;
    }
    if (!opt.count("--variant") || !opt.count("--dist") || !opt.count("--seed")) return usage("--variant, --dist and --seed are required");
    const std::string variant = opt["--variant"], dist = opt["--dist"];
    if (!p1::variant_allowed(fn, variant)) return usage(("variant '" + variant + "' is not allowed for fn '" + fn + "'").c_str());
    if (dist.size() != 2 || dist[0] != 'D' || dist[1] < '0' || dist[1] > '3') return usage("--dist must be D0, D1, D2 or D3");
    try {
        for (const std::string& line : p1::stream_lines(fn, variant, dist[1] - '0', seed, n, block)) std::printf("%s\n", line.c_str());
    } catch (const std::exception& e) {
        std::fprintf(stderr, "kc_num_stream: %s\n", e.what());
        return 3;
    }
    return 0;
}
