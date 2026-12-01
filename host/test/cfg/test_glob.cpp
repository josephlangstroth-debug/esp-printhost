// SPDX-License-Identifier: GPL-3.0-only
#include "tests.h"
#include "testkit.h"

#include "ph/cfg/glob.h"
#include "ph/cfg/vfs.h"

#include <string>
#include <vector>

namespace cfgt {

using namespace ph::cfg;
using nlohmann::json;

namespace {

struct Tree {
    MemBackend mem;
    Vfs vfs;
    Tree() { vfs.mount("/v", &mem); }
    void file(const std::string& v) { mem.put(v.substr(2), ""); }  // "/v/x" -> "/x"
    void dir(const std::string& v) { mem.mkdir(v.substr(2)); }
};

std::vector<std::string> gl(Tree& t, const std::string& pat) { return glob_match(t.vfs, pat); }

}  // namespace

void test_fnmatch_vectors() {
    auto cases = read_jsonl(std::string(vector_dir()) + "/unit/fnmatch.jsonl");
    CHECK(cases.size() >= 480);
    for (auto& c : cases) {
        const std::string op = c["op"];
        if (op == "one") {
            std::string name = c["in"][0], pat = c["in"][1];
            if (fnmatch_case(name, pat) != c["expect"].get<bool>()) { std::printf("fnmatch '%s' '%s'\n", name.c_str(), pat.c_str()); CHECK(false); }
            else CHECK(true);
        } else if (op == "many") {
            std::string pat = c["in"][1];
            for (size_t i = 0; i < c["in"][0].size(); ++i) {
                std::string name = c["in"][0][i];
                if (fnmatch_case(name, pat) != c["expect"][i].get<bool>()) { std::printf("fnmatch '%s' '%s'\n", name.c_str(), pat.c_str()); CHECK(false); }
                else CHECK(true);
            }
        } else {
            std::printf("unknown op %s\n", op.c_str());
            CHECK(false);
        }
    }
}

void test_fnmatch_question_mark_matches_one_code_point() {
    CHECK(fnmatch_case("\xC3\xA9", "?"));
    CHECK(!fnmatch_case("\xC3\xA9", "??"));
    CHECK(fnmatch_case("\xC3\xA9\xC3\xA9", "??"));
    CHECK(!fnmatch_case("\xC3", "?"));  // invalid UTF-8 never matches
    CHECK(!fnmatch_case("a", "\xC3"));
}

void test_glob_vectors() {
    auto cases = read_jsonl(std::string(vector_dir()) + "/unit/glob.jsonl");
    CHECK(cases.size() >= 80);
    for (auto& c : cases) {
        Tree t;
        for (auto& kv : c["files"].items()) t.file(kv.key());
        for (auto& d : c["dirs"]) t.dir(d.get<std::string>());
        const std::string pat = c["pattern"];
        std::vector<std::string> want = c["expect"].get<std::vector<std::string>>();
        if (gl(t, pat) != want) {
            std::printf("glob '%s' (%s)\n", pat.c_str(), c["id"].get<std::string>().c_str());
            CHECK(false);
        } else {
            CHECK(true);
        }
    }
}

void test_glob_hidden_rule_depends_on_pattern_dot() {
    Tree t;
    t.file("/v/d/.hid");
    t.file("/v/d/vis");
    CHECK(gl(t, "/v/d/.*") == std::vector<std::string>{"/v/d/.hid"});
    CHECK(gl(t, "/v/d/[.]*").empty());
    CHECK(gl(t, "/v/d/*") == std::vector<std::string>{"/v/d/vis"});
}

void test_glob_sorted_by_codepoint_dash_before_dot() {
    Tree t;
    for (const char* n : {"a.cfg", "a-b.cfg", "a_b.cfg", "A.cfg"}) t.file(std::string("/v/") + n);
    CHECK(gl(t, "/v/*.cfg") == (std::vector<std::string>{"/v/A.cfg", "/v/a-b.cfg", "/v/a.cfg", "/v/a_b.cfg"}));
}

void test_glob_trailing_slash_matches_directories_only() {
    Tree t;
    t.file("/v/sub/in.cfg");
    t.file("/v/x.cfg");
    t.dir("/v/emptydir");
    CHECK(gl(t, "/v/sub/") == std::vector<std::string>{"/v/sub/"});
    CHECK(gl(t, "/v/x.cfg/").empty());
    CHECK(gl(t, "/v/*/") == (std::vector<std::string>{"/v/emptydir/", "/v/sub/"}));
    CHECK(gl(t, "/v/x*/").empty());
}

void test_glob_nonmagic_basename_after_magic_dir_uses_lexists() {
    Tree t;
    t.file("/v/sub/x.cfg");   // a file named x.cfg
    t.dir("/v/other/x.cfg");  // a directory named x.cfg
    t.file("/v/none/y.cfg");
    CHECK(gl(t, "/v/*/x.cfg") == (std::vector<std::string>{"/v/other/x.cfg", "/v/sub/x.cfg"}));
}

}  // namespace cfgt
