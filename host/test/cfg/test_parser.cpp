// SPDX-License-Identifier: GPL-3.0-only
#include "tests.h"
#include "testkit.h"
#include "result_json.h"

#include "ph/cfg/reader.h"
#include "ph/cfg/store.h"

#include <string>
#include <vector>

namespace cfgt {

using namespace ph::cfg;
using nlohmann::json;

namespace {

struct Parsed {
    ConfigStore st;
    ReadStatus rs;
    explicit Parsed(const std::string& text, const Limits& lim = Limits{}) : st(lim) {
        uint16_t f = st.add_file("x.cfg");
        rs = append_fileconfig(st, lim, text, "x.cfg", f, 1);
    }
    json sections() const { return store_sections_json(st); }
    json defaults() const { return store_defaults_json(st); }
    // value of an option as a string ("<none>" when absent)
    std::string val(const std::string& sec, const std::string& opt) const {
        auto v = st.get_raw(sec, opt);
        return v ? std::string(*v) : std::string("<none>");
    }
};

}  // namespace

void test_parser_vectors() {
    auto cases = read_jsonl(std::string(vector_dir()) + "/reader/parser.jsonl");
    CHECK(cases.size() >= 140);
    int compared = 0, skipped = 0, inexact = 0, host_refused = 0;
    for (auto& c : cases) {
        const std::string id = c["id"];
        const json& ex = c["expect"];
        if (ex["files"].size() > 1) { ++skipped; continue; }  // includes are read by the file reader (Task 8)
        json r = run_parser_case(c);
        if (r.contains("skip")) { ++skipped; continue; }
        ++compared;
        bool okc = r["ok"] == ex["ok"];
        if (!okc) { std::printf("parser %s: ok differs\n", id.c_str()); CHECK(false); continue; }
        if (ex["ok"].get<bool>() && !r["host"].empty()) {
            // host-refused (plan decision 3): option names are lower-cased by ASCII rules only, Python lower-cases Unicode;
            // never compared against Klipper on sections, the parse outcome (ok) is.
            ++host_refused;
            for (auto& h : r["host"]) CHECK(h == "ph-nonascii-name");
        } else if (ex["ok"].get<bool>()) {
            if (r["sections"] != ex["sections"] || r["defaults"] != ex["defaults"]) {
                std::printf("parser %s: sections/defaults differ\n", id.c_str());
                CHECK(false);
            } else CHECK(true);
        } else {
            if (r["error"]["class"] != ex["error"]["class"]) {
                std::printf("parser %s: error class %s != %s\n", id.c_str(), r["error"]["class"].dump().c_str(), ex["error"]["class"].dump().c_str());
                CHECK(false);
            } else CHECK(true);
            if (r["error"]["inexact"].get<bool>()) {
                ++inexact;  // text of a non-ASCII repr is compared on the class only (plan decision 3)
            } else if (r["error"]["text"] != ex["error"]["text"]) {
                std::printf("parser %s: error text differs\n  got:  %s\n  want: %s\n", id.c_str(), r["error"]["text"].dump().c_str(), ex["error"]["text"].dump().c_str());
                CHECK(false);
            } else CHECK(true);
        }
    }
    std::printf("parser_vectors: %d compared (%d of them host-refused, compared on ok only), %d left to Task 8 (includes, unreadable main), %d with inexact error text\n", compared, host_refused, skipped, inexact);
    CHECK(compared >= 100);
}

void test_parser_tab_hash_adds_blank_line_semicolon_does_not() {
    CHECK(Parsed("[a]\ng:\n\t# note\n\tx\n").val("a", "g") == "\n\nx");
    CHECK(Parsed("[a]\ng:\n\t; note\n\tx\n").val("a", "g") == "\nx");
    CHECK(Parsed("[a]\ng:\n  one\n\n  two\n").val("a", "g") == "\none\n\ntwo");
}

void test_parser_first_delimiter_wins() {
    CHECK(Parsed("[a]\na = b: c\n").val("a", "a") == "b: c");
    CHECK(Parsed("[a]\na: b = c\n").val("a", "a") == "b = c");
    CHECK(Parsed("[a]\nKey Name : v\n").val("a", "key name") == "v");
}

void test_parser_header_is_greedy_and_trailing_text_ignored() {
    Parsed p("[a] junk\nk=1\n[b] c]\nx=2\n");
    CHECK(p.sections() == json::parse(R"([{"name":"a","options":[["k","1"]]},{"name":"b] c","options":[["x","2"]]}])"));
    Parsed q("[ ]\n");
    CHECK(q.st.has_section(" "));
    CHECK(q.rs.code == ReadStatus::Ok);
}

void test_parser_inline_comment_rules() {
    Parsed p("[a]\nk = 1;2\ny: 1 ;2\nz = a #b\n");
    CHECK(p.val("a", "k") == "1;2");
    CHECK(p.val("a", "y") == "1");
    CHECK(p.val("a", "z") == "a");
}

void test_parser_repeated_option_keeps_first_position() {
    Parsed p("[a]\nk: 1\nk: 2\nj: 3\nk: 4\n");
    CHECK(p.sections() == json::parse(R"([{"name":"a","options":[["k","4"],["j","3"]]}])"));
}

void test_parser_continuation_needs_deeper_indent_than_the_opening_line() {
    Parsed p("[a]\nk: v\n  [b]\n  x: 1\n");
    CHECK(p.st.sections().size() == 1);
    CHECK(p.val("a", "k") == "v\n[b]\nx: 1");
}

void test_parser_default_section_is_not_a_section() {
    Parsed p("[DEFAULT]\nd: 1\n[a]\nk: 2\n");
    CHECK(p.defaults() == json::parse(R"([["d","1"]])"));
    CHECK(p.sections() == json::parse(R"([{"name":"a","options":[["k","2"]]}])"));
    CHECK(p.st.has_option("a", "d"));
    CHECK(p.st.has_option("", "d"));
    CHECK(p.st.has_option("DEFAULT", "d"));
    CHECK(!p.st.has_option("missing", "d"));
    CHECK(!p.st.has_section("DEFAULT"));
    CHECK(p.st.find("DEFAULT") == nullptr);
    std::vector<std::string_view> o;
    p.st.options("a", o);
    CHECK(o.size() == 2 && o[0] == "k" && o[1] == "d");
}

void test_parser_error_missing_header_text_and_midbuffer_state() {
    Parsed p("k: v\n");
    CHECK(p.rs.code == ReadStatus::MissingSectionHeader);
    CHECK(p.rs.text == "File contains no section headers.\nfile: 'x.cfg', line: 1\n'k: v\\n'");
}

void test_parser_error_parsing_errors_collects_every_bad_line() {
    Parsed p("[a]\njunk\nk: v\nmore\n");
    CHECK(p.rs.code == ReadStatus::ParsingError);
    CHECK(p.rs.text == "Source contains parsing errors: 'x.cfg'\n\t[line  2]: 'junk\\n'\n\t[line  4]: 'more\\n'");
    Parsed q("[a]\n= x\nk: 1\n");
    CHECK(q.rs.code == ReadStatus::ParsingError);
    CHECK(q.rs.text == "Source contains parsing errors: 'x.cfg'\n\t[line  2]: '= x\\n'");
}

void test_parser_nonascii_name_is_host_issue_and_parsing_continues() {
    Parsed p("[\xC3\xA9]\nk: 1\n");
    CHECK(p.st.has_section("\xC3\xA9"));
    CHECK(p.rs.host.size() == 1);
    if (!p.rs.host.empty()) {
        CHECK(p.rs.host[0].code == "ph-nonascii-name");
        CHECK(p.rs.host[0].where.line == 1);
    }
    CHECK(p.rs.code == ReadStatus::Ok);
    Parsed q("[a]\n\xC3\x89x: 1\nj: 2\n");
    CHECK(q.val("a", "\xC3\x89x") == "1");
    CHECK(q.val("a", "j") == "2");
    CHECK(q.rs.host.size() == 1);
    if (!q.rs.host.empty()) {
        CHECK(q.rs.host[0].code == "ph-nonascii-name");
        CHECK(q.rs.host[0].where.line == 2);
    }
}

void test_limit_sections_over_max_is_overflow() {
    Limits l;
    l.max_sections = 2;
    Parsed p("[a]\nk: 1\n[b]\nk: 2\n[c]\nk: 3\n[a]\nz: 9\nmore junk without delimiter\n", l);
    CHECK(p.st.overflow() == "ph-limit-sections");
    CHECK(p.st.sections().size() == 2);
    CHECK(!p.st.has_section("c"));
    CHECK(p.rs.code == ReadStatus::ParsingError);  // parsing went on to the end
}

void test_limit_options_over_max_is_overflow() {
    Limits l;
    l.max_options = 2;
    Parsed p("[a]\nk: 1\nj: 2\nm: 3\n[b]\nbad line\n", l);
    CHECK(p.st.overflow() == "ph-limit-options");
    CHECK(p.val("a", "k") == "1");
    CHECK(p.val("a", "m") == "<none>");
    CHECK(p.rs.code == ReadStatus::ParsingError);
}

void test_limit_line_over_max_is_host_issue() {
    Limits l;
    l.max_line_bytes = 8;
    Parsed p("[a]\nk: 12345\nbad\n", l);  // "k: 12345" is 8 bytes, fine
    CHECK(p.rs.host.empty());
    Parsed q("[a]\nk: 123456\nbad\n", l);  // 9 bytes
    CHECK(q.rs.host.size() == 1);
    if (!q.rs.host.empty()) {
        CHECK(q.rs.host[0].code == "ph-limit-line");
        CHECK(q.rs.host[0].where.line == 2);
    }
    CHECK(q.rs.code == ReadStatus::ParsingError);  // a later parse error is still reported
}

// B1: a buffer of 5,000 non-ASCII section and option names lists the first 16 and one summary; the first issue is unchanged
void test_limit_nonascii_names_issues_are_capped() {
    std::string text;
    for (int i = 0; i < 5000; ++i) text += "[\xC3\xA9]\nk\xC3\xA9 = 1\n";
    Parsed p(text);
    CHECK(p.rs.host.size() == 17);  // 16 listed (sections and options share the code's cap) + 1 summary
    if (p.rs.host.size() >= 2) {
        CHECK(p.rs.host[0].code == "ph-nonascii-name");
        CHECK(p.rs.host[0].where.line == 1);
        CHECK(p.rs.host[0].text == "section name has a byte >= 0x80");
        CHECK(p.rs.host[0].count == 1);
        const HostIssue& last = p.rs.host.back();
        CHECK(last.code == "ph-nonascii-name");
        CHECK(last.count == 10000 - 16);
        CHECK(last.where.line == 17);  // the first line that was not listed (lines 1..16 were)
    }
    CHECK(p.rs.code == ReadStatus::Ok);
}

void test_limit_line_issues_are_capped() {
    Limits l;
    l.max_line_bytes = 4;
    std::string text = "[a]\n";
    for (int i = 0; i < 3000; ++i) text += "k = 123456\n";
    Parsed p(text, l);
    CHECK(p.rs.host.size() == 17);
    if (p.rs.host.size() == 17) {
        CHECK(p.rs.host[0].code == "ph-limit-line");
        CHECK(p.rs.host[0].where.line == 2);
        CHECK(p.rs.host[16].count == 3000 - 16);
        CHECK(p.rs.host[16].where.line == 18);
    }
    Parsed few(text.substr(0, 4 + 16 * 11), l);  // exactly 16 offending lines: all listed, no summary
    CHECK(few.rs.host.size() == 16);
}

void test_limit_arena_over_max_is_overflow() {
    Limits l;
    l.max_arena_bytes = 64;
    Parsed p("[a]\nk: " + std::string(80, 'x') + "\nbad\n", l);
    CHECK(p.st.overflow() == "ph-limit-text");
    CHECK(p.val("a", "k") == "<none>");
    CHECK(p.rs.code == ReadStatus::ParsingError);
}

void test_store_freeze_drops_orphans_and_keeps_order() {
    Parsed p("[a]\nk: one\nk: two\nk: three\nj: 7\n[DEFAULT]\nd: dd\n");
    CHECK(p.st.arena_bytes() > 0);
    json before_s = p.sections(), before_d = p.defaults();
    p.st.freeze();
    size_t live = 0;
    for (const SectionRec& s : p.st.sections()) {
        live += p.st.name_of(s).size();
        for (const OptionRec& o : s.opts) live += p.st.name_of(o).size() + p.st.value_of(o).size();
    }
    for (const OptionRec& o : p.st.defaults().opts) live += p.st.name_of(o).size() + p.st.value_of(o).size();
    CHECK(p.st.arena_bytes() == live);
    CHECK(p.sections() == before_s);
    CHECK(p.defaults() == before_d);
    CHECK(p.val("a", "k") == "three");
    // a copy is independent
    ConfigStore c = p.st;
    c.set_value(c.open_section("a", Origin{}), "k", "changed", Origin{});
    CHECK(p.val("a", "k") == "three");
    CHECK(std::string(*c.get_raw("a", "k")) == "changed");
}

}  // namespace cfgt
