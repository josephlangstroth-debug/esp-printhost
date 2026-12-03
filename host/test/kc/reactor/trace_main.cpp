// SPDX-License-Identifier: GPL-3.0-only
// kc_trace_run <trace> [--out <file>] [--fiber-cap N]: runs a G3 trace script through ph::kc::Reactor and writes the event lines (contract 4.6).
// Exit 0 ok; 2 usage (also an unreadable trace or output file); 4 malformed trace.
#include "trace_runner.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

static int usage() {
    std::fprintf(stderr, "usage: kc_trace_run <trace> [--out <file>] [--fiber-cap N]\n");
    return 2;
}

int main(int argc, char** argv) {
    const char* trace = nullptr;
    const char* out = nullptr;
    size_t cap = 16;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            out = argv[++i];
        } else if (std::strcmp(argv[i], "--fiber-cap") == 0 && i + 1 < argc) {
            char* end = nullptr;
            unsigned long n = std::strtoul(argv[++i], &end, 10);
            if (!*argv[i] || *end || n == 0 || n > 1000000) return usage();
            cap = n;
        } else if (argv[i][0] != '-' && !trace) {
            trace = argv[i];
        } else {
            return usage();
        }
    }
    if (!trace) return usage();
    std::ifstream in(trace, std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "kc_trace_run: cannot read %s\n", trace);
        return 2;
    }
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::string result;
    try {
        result = ph::kc::trace::run_trace_text(text, cap);
    } catch (const ph::kc::trace::TraceMalformed& e) {
        std::fprintf(stderr, "kc_trace_run: malformed trace: %s\n", e.what());
        return 4;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "kc_trace_run: %s\n", e.what());
        return 1;
    }
    if (out) {
        std::ofstream o(out, std::ios::binary | std::ios::trunc);
        o << result;
        if (!o) {
            std::fprintf(stderr, "kc_trace_run: cannot write %s\n", out);
            return 2;
        }
    } else {
        std::fwrite(result.data(), 1, result.size(), stdout);
    }
    return 0;
}
