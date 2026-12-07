// SPDX-License-Identifier: GPL-3.0-only
// Replays the scripted sequences of host/tools/kc_g3/vp_py.py (the spec file) through ph::kc::VirtualPoller and ph::kc::Feed and prints the results in
// the format of vp_py.py's py.txt; G3 stage 4 compares the two files byte for byte.
//   kc_vp_run SPEC > cpp.txt
#include <ph/kc/clock.h>
#include <ph/kc/feed.h>
#include <ph/kc/poller.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
using namespace ph::kc;

static std::string bits(double x) {
    uint64_t u;
    std::memcpy(&u, &x, sizeof u);
    char b[17];
    std::snprintf(b, sizeof b, "%016llx", (unsigned long long)u);
    return b;
}
static double hx(const std::string& s) { return std::strtod(s.c_str(), nullptr); }

static int run(int argc, char** argv) {
    if (argc != 2) return 2;
    std::ifstream in(argv[1]);
    std::string line;
    std::vector<std::string> lines;
    while (std::getline(in, line)) lines.push_back(line);
    size_t i = 0;
    const FdId FEEDFD = 7;
    while (i < lines.size()) {
        std::istringstream h(lines[i++]);
        std::string tag, t0s, rtfs, eofs;
        int sid, rounding, reg0, nch;
        h >> tag >> sid >> t0s >> rtfs >> rounding >> eofs >> reg0 >> nch;
        if (h.fail() || tag != "SCN" || nch < 0) { std::fprintf(stderr, "bad spec line %zu\n", i); return 3; }
        double t0 = hx(t0s), rtf = hx(rtfs), eof = hx(eofs);
        std::vector<FeedChunk> chunks;
        for (int k = 0; k < nch; k++) {
            if (i >= lines.size()) { std::fprintf(stderr, "spec ends inside scenario %d\n", sid); return 3; }
            std::istringstream c(lines[i++]);
            std::string ctag, ats;
            int len;
            c >> ctag >> ats >> len;
            if (c.fail() || len < 0) { std::fprintf(stderr, "bad spec line %zu\n", i); return 3; }
            chunks.push_back(FeedChunk{hx(ats), std::string((size_t)len, 'A')});
        }
        VirtualClock clock(t0);
        Feed feed(t0 + rtf, chunks, eof);
        VirtualPoller p(clock, &feed, FEEDFD);
        p.set_feed_rounding_ms(rounding != 0);
        if (reg0) p.add(FEEDFD, true, false);
        std::printf("SCN %d\n", sid);
        while (i < lines.size() && lines[i].compare(0, 4, "SCN ") != 0) {
            std::istringstream o(lines[i++]);
            std::string op;
            o >> op;
            if (op == "poll") {
                int ms;
                o >> ms;
                std::vector<PollEvent> ev;
                p.wait(ms, ev);
                std::string names;
                for (const PollEvent& e : ev) names += e.fd == kAsyncFd ? 'A' : e.fd == FEEDFD ? 'F' : '?';
                std::printf("P %d %s %s\n", ms, bits(clock.monotonic()).c_str(), names.empty() ? "-" : names.c_str());
            } else if (op == "adv") {
                std::string s;
                o >> s;
                clock.advance(hx(s));
                std::printf("T %s\n", bits(clock.monotonic()).c_str());
            } else if (op == "wake") {
                p.wake();
            } else if (op == "read") {
                int n;
                o >> n;
                std::vector<uint8_t> buf((size_t)n);
                size_t got = feed.read(clock.monotonic(), buf.data(), (size_t)n);
                std::printf("R %d %zu\n", n, got);
            } else if (op == "reg") {
                p.add(FEEDFD, true, false);
            } else if (op == "unreg") {
                p.remove(FEEDFD);
            } else if (op == "mod") {
                int b;
                o >> b;
                p.modify(FEEDFD, b != 0, false);
            } else {
                std::fprintf(stderr, "bad op %s\n", op.c_str());
                return 4;
            }
        }
        std::printf("END %d %s\n", sid, bits(clock.monotonic()).c_str());
    }
    return 0;
}

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {   // a limit or any other error of the poller is a failure of the run, never a result line
        std::fprintf(stderr, "kc_vp_run: %s\n", e.what());
        return 5;
    }
}
