// SPDX-License-Identifier: GPL-3.0-only
// The fuzz machinery: canonical JSON against Python, the six edit operations, and the committed slices (300 cases per kind made by
// gen_fuzz.py from the synthetic seeds) through the code `cfg_diff fuzz` uses.
#include "tests.h"
#include "testkit.h"
#include "fuzz_apply.h"

#include <string>

namespace cfgt {

using nlohmann::json;

namespace {

FuzzEnv slice_env() {
    const std::string v = vector_dir();
    return FuzzEnv{v + "/../fuzz-seeds", v + "/../ref/chains"};
}

void replay_slice(const char* kind) {
    auto lines = read_jsonl(std::string(vector_dir()) + "/fuzz-slice/" + kind + ".jsonl");
    CHECK(lines.size() >= 300);
    const FuzzEnv env = slice_env();
    int bad = 0;
    for (const json& line : lines) {
        const FuzzResult r = fuzz_check(kind, line, env);
        CHECK(r.verdict != Verdict::Mismatch);
        if (r.verdict == Verdict::Mismatch && ++bad <= 10) std::printf("  %s: %s\n", line["id"].get<std::string>().c_str(), r.what.c_str());
    }
}

}  // namespace

void test_canon_json_matches_python() {
    auto cases = read_jsonl(std::string(vector_dir()) + "/unit/canon.jsonl");
    CHECK(cases.size() >= 40);
    for (const json& c : cases) {
        const std::string got = canon_json(c["in"]);
        CHECK(got == c["expect"].get<std::string>());
        if (got != c["expect"].get<std::string>()) std::printf("  %s: got %s want %s\n", c["id"].get<std::string>().c_str(), got.c_str(), c["expect"].get<std::string>().c_str());
    }
}

void test_fuzz_apply_ops_by_hand() {
    const std::string t = "a\nb\nc";
    auto one = [&](const char* edit) { return apply_edits(t, json::array({json::parse(edit)})); };
    CHECK(one(R"({"op":"ins","pos":1,"text":"X"})") == "aX\nb\nc");
    CHECK(one(R"({"op":"del","pos":1,"len":2})") == "a\nc");
    CHECK(one(R"({"op":"dup","pos":0,"len":2,"at":4})") == "a\nb\na\nc");
    CHECK(one(R"({"op":"rep","pos":2,"len":1,"text":"Z"})") == "a\nZ\nc");
    CHECK(one(R"({"op":"trunc","pos":3})") == "a\nb");
    CHECK(one(R"({"op":"swap","i":0,"j":2})") == "c\nb\na");
    CHECK(one(R"({"op":"del","pos":99,"len":5})") == t);  // clamped: nothing to delete
    CHECK(one(R"({"op":"swap","i":0,"j":5})") == one(R"({"op":"swap","i":0,"j":2})"));
    CHECK(one(R"({"op":"ins","pos":99,"hex":"ff00"})") == t + std::string("\xff\x00", 2));
    CHECK(apply_edits(t, json::array({json::parse(R"({"op":"del","pos":0,"len":2})"), json::parse(R"({"op":"ins","pos":0,"text":"Q"})")})) == "Qb\nc");
}

void test_fuzz_slice_reader() { replay_slice("reader"); }
void test_fuzz_slice_getter() { replay_slice("getter"); }
void test_fuzz_slice_glob() { replay_slice("glob"); }
void test_fuzz_slice_pins() { replay_slice("pins"); }
void test_fuzz_slice_save() { replay_slice("save"); }

}  // namespace cfgt
