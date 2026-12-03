// SPDX-License-Identifier: GPL-3.0-only
// Shared main() of every kc test executable (library kc_testmain); see kctest.h for the command line and the exit codes.
#include "kctest.h"
#include <exception>

int g_fail = 0, g_pass = 0;

namespace kct {
namespace {
struct Entry { const char* name; TestFn fn; const char* file; };
std::vector<Entry>& registry() { static std::vector<Entry> r; return r; }   // function-local: safe against static init order
bool g_skipped = false;
std::string g_skip_why;
struct SkipNow { std::string why; };
}  // namespace

Reg::Reg(const char* name, TestFn fn, const char* file) { registry().push_back({name, fn, file}); }
void skip(const char* why) { g_skipped = true; g_skip_why = why ? why : ""; }
void skip_now(const char* why) { throw SkipNow{why ? why : ""}; }
}  // namespace kct

int main(int argc, char** argv) {
    using namespace kct;
    const char* filter = nullptr;
    bool list = false;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--list") == 0) list = true;
        else if (!filter) filter = argv[i];
        else { std::fprintf(stderr, "usage: %s [--list | name-substring]\n", argv[0]); return 2; }
    }
    std::vector<Entry> sel;
    for (const Entry& e : registry())
        if (!filter || std::strstr(e.name, filter)) sel.push_back(e);
    if (list) { for (const Entry& e : sel) std::printf("%s\n", e.name); return 0; }
    if (sel.empty()) { std::printf("no test matches '%s'\n", filter ? filter : ""); return 2; }

    int passed = 0, failed = 0, skipped = 0;
    for (const Entry& e : sel) {
        g_skipped = false; g_skip_why.clear();
        int fail_before = g_fail;
        try { e.fn(); }
        catch (const SkipNow& s) { g_skipped = true; g_skip_why = s.why; }
        catch (const std::exception& ex) { g_fail++; std::printf("FAIL %s: uncaught exception: %s\n", e.name, ex.what()); }
        catch (...) { g_fail++; std::printf("FAIL %s: uncaught non-std exception\n", e.name); }
        if (g_fail != fail_before) { failed++; std::printf("FAIL %s\n", e.name); }
        else if (g_skipped) { skipped++; std::printf("SKIP %s: %s\n", e.name, g_skip_why.c_str()); }
        else { passed++; std::printf("ok   %s\n", e.name); }
        std::fflush(stdout);
    }
    std::printf("%d passed, %d failed, %d skipped\n", passed, failed, skipped);
    return failed ? 1 : skipped ? 77 : 0;
}
