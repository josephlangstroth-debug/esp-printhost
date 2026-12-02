// SPDX-License-Identifier: GPL-3.0-only
#include "tests.h"
#include "testkit.h"

#include "ph/cfg/limits.h"
#include "ph/cfg/pyrules.h"

#include <string>

namespace cfgt {

using namespace ph::cfg;
using nlohmann::json;

namespace {
std::vector<json> load(const char* section) {
    return read_jsonl(std::string(vector_dir()) + "/unit/" + section + ".jsonl");
}
std::vector<json> load_op(const char* op) {
    std::vector<json> r;
    for (auto& c : load("pyrules"))
        if (c["op"] == op) r.push_back(c);
    return r;
}
bool sv_eq(std::string_view a, const std::string& b) { return std::string(a) == b; }
}  // namespace

void test_pyrules_whitespace_set_is_29() {
    int n = 0;
    for (char32_t c = 0; c <= 0x10FFFF; ++c)
        if (is_py_space(c)) ++n;
    CHECK(n == 29);
    for (char32_t c : {0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x1C, 0x1D, 0x1E, 0x1F, 0x20, 0x85, 0xA0, 0x1680, 0x2028, 0x2029, 0x202F, 0x205F, 0x3000})
        CHECK(is_py_space(c));
    for (char32_t c = 0x2000; c <= 0x200A; ++c) CHECK(is_py_space(c));
    for (char32_t c : {0x200B, 0x180E, 0xFEFF, 0x2060}) CHECK(!is_py_space(c));
}

void test_pyrules_strip_vectors() {
    auto cases = load_op("strip");
    CHECK(cases.size() >= 100);
    for (auto& c : cases) {
        std::string in = c["in"].get<std::string>();
        auto& e = c["expect"];
        bool a = sv_eq(py_strip(in), e["both"].get<std::string>());
        bool b = sv_eq(py_lstrip(in), e["left"].get<std::string>());
        bool d = sv_eq(py_rstrip(in), e["right"].get<std::string>());
        if (!(a && b && d)) std::printf("strip case %s\n", c["id"].get<std::string>().c_str());
        CHECK(a);
        CHECK(b);
        CHECK(d);
    }
    // an invalid byte is never whitespace
    CHECK(sv_eq(py_strip(std::string("\xA0x\xA0")), std::string("\xA0x\xA0")));
    CHECK(sv_eq(py_strip(std::string(" \xE2\x82")), std::string("\xE2\x82")));
}

void test_pyrules_indent_counts_code_points_not_bytes() {
    CHECK(py_indent("\xC2\xA0\xC2\xA0x") == 2);
    CHECK(py_indent("\tx") == 1);
    CHECK(py_indent("   ") == 0);
    CHECK(py_indent("") == 0);
    CHECK(py_indent("\xE2\x80\x83x") == 1);
    auto cases = load_op("indent");
    CHECK(cases.size() >= 15);
    for (auto& c : cases) {
        size_t got = py_indent(c["in"].get<std::string>());
        if (got != c["expect"].get<size_t>()) std::printf("indent case %s\n", c["id"].get<std::string>().c_str());
        CHECK(got == c["expect"].get<size_t>());
    }
}

void test_pyrules_utf8_valid_vectors() {
    auto cases = load_op("utf8");
    CHECK(cases.size() >= 30);
    for (auto& c : cases) {
        std::string raw = hex_decode(c["in"].get<std::string>());
        bool got = utf8_valid(raw);
        if (got != c["expect"].get<bool>()) std::printf("utf8 case %s\n", c["id"].get<std::string>().c_str());
        CHECK(got == c["expect"].get<bool>());
    }
    char32_t cp = 0;
    CHECK(utf8_decode("\xF0\x9F\x98\x80", 0, cp) == 4 && cp == 0x1F600);
    CHECK(utf8_decode("a\xC3\xA9", 1, cp) == 2 && cp == 0xE9);
    CHECK(utf8_decode("\xC3", 0, cp) == 0);
    CHECK(utf8_decode("a", 1, cp) == 0);
}

void test_pyrules_repr_vectors() {
    auto cases = load_op("repr");
    CHECK(cases.size() >= 20);
    for (auto& c : cases) {
        PyRepr r = py_repr_str(c["in"].get<std::string>());
        auto& e = c["expect"];
        if (e["exact"].get<bool>()) {
            if (r.text != e["text"].get<std::string>() || r.inexact) std::printf("repr case %s\n", c["id"].get<std::string>().c_str());
            CHECK(r.text == e["text"].get<std::string>());
            CHECK(!r.inexact);
        } else {
            CHECK(r.inexact);
        }
    }
}

void test_pyrules_ascii_lower_leaves_high_bytes() {
    auto cases = load_op("lower");
    CHECK(cases.size() >= 10);
    for (auto& c : cases) {
        std::string in = c["in"].get<std::string>();
        bool ok = ascii_lower(in) == c["expect"].get<std::string>();
        if (!ok) std::printf("lower case %s\n", c["id"].get<std::string>().c_str());
        CHECK(ok);
    }
    CHECK(is_ascii("abc"));
    CHECK(!is_ascii("a\xC3\xA9"));
    CHECK(is_ascii(""));
}

void test_limits_defaults_match_design_13() {
    Limits l;
    CHECK(l.max_file_bytes == 256u * 1024);
    CHECK(l.max_files_read == 256);
    CHECK(l.max_include_depth == 16);
    CHECK(l.max_glob_matches == 256);
    CHECK(l.max_sections == 1024);
    CHECK(l.max_options == 8192);
    CHECK(l.max_line_bytes == 64u * 1024);
    CHECK(l.max_arena_bytes == 1024u * 1024);
}

}  // namespace cfgt
