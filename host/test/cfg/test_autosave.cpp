// SPDX-License-Identifier: GPL-3.0-only
#include "tests.h"
#include "testkit.h"
#include "compare.h"
#include "result_json.h"

#include "ph/cfg/autosave.h"
#include "ph/cfg/loader.h"
#include "ph/cfg/reader.h"
#include "ph/cfg/vfs.h"

#include <string>
#include <vector>

namespace cfgt {

using namespace ph::cfg;
using nlohmann::json;

namespace {

const std::string H(kAutosaveHeader);
const std::string BLK = H + "#*# [a]\n#*# k = 9\n";

struct One {
    MemBackend mem;
    Vfs vfs;
    Loaded l;
    explicit One(const std::string& text) {
        vfs.mount("/v", &mem);
        mem.put("/main.cfg", text);
        l = load_main_config(vfs, "/v/main.cfg");
    }
};

std::string val(const ConfigStore& st, const std::string& sec, const std::string& opt) {
    auto v = st.get_raw(sec, opt);
    return v ? std::string(*v) : std::string("<none>");
}

std::vector<std::string> names(const ConfigStore& st) {
    std::vector<std::string> out;
    for (const SectionRec& s : st.sections()) out.push_back(std::string(st.name_of(s)));
    return out;
}

size_t own_options(const ConfigStore& st, const std::string& sec) {
    const SectionRec* s = st.find(sec);
    return s ? s->opts.size() : 9999;
}

std::string first_error(const Loaded& l) {
    const Diag* d = l.report.klipper_first();
    return d ? d->text : std::string("<none>");
}

ConfigStore store_of(const std::string& text) {
    ConfigStore st;
    uint16_t f = st.add_file("/v/x.cfg");
    append_fileconfig(st, Limits{}, text, "/v/x.cfg", f, 1);
    return st;
}

const std::vector<std::string> kFields = {"files", "sections", "defaults", "raw_config", "autosave", "warnings"};

}  // namespace

void test_autosave_vectors() {
    auto cases = read_jsonl(std::string(vector_dir()) + "/reader/autosave.jsonl");
    CHECK(!cases.empty());
    int exact = 0, host = 0, inexact = 0;
    for (auto& c : cases) {
        json r = run_reader_case(c);
        Mismatch m = compare_result(c["expect"], r, kFields);
        switch (m.verdict) {
            case Verdict::Exact: ++exact; CHECK(true); break;
            case Verdict::HostRefused: ++host; CHECK(true); break;
            case Verdict::Inexact: ++inexact; CHECK(true); break;
            case Verdict::Mismatch: std::printf("%s: %s\n", c["id"].get<std::string>().c_str(), m.what.c_str()); CHECK(false); break;
        }
    }
    std::printf("autosave_vectors: exact=%d host-refused=%d inexact=%d of %zu\n", exact, host, inexact, cases.size());
    CHECK(exact + host + inexact == static_cast<int>(cases.size()));
}

void test_autosave_find_return_values() {
    AutosaveSplit a = find_autosave_data("[a]\n");
    CHECK(a.regular == "[a]\n" && a.autosave == "\n\n" && a.warning == 0);
    AutosaveSplit b = find_autosave_data("[a]\n" + H);
    CHECK(b.regular == "[a]\n" && b.autosave == "\n\n" && b.warning == 0);
    AutosaveSplit c = find_autosave_data("[a]\n" + H + "#*# [a]\n#*# k = 9\n#*#\n");
    CHECK(c.regular == "[a]\n" && c.autosave == "\n[a]\nk = 9\n\n" && c.warning == 0);
    const std::string junk = "[a]\n" + BLK + "junk";
    AutosaveSplit d = find_autosave_data(junk);
    CHECK(d.regular == junk && d.autosave.empty() && d.warning == 2);
    const std::string tail = "[a]\n" + H + "#*#x\n";
    AutosaveSplit e = find_autosave_data(tail);
    CHECK(e.regular == tail && e.autosave.empty() && e.warning == 2);
    const std::string twice = "[a]\n" + H + "#*# [x]\n" + H + "#*# [y]\n";
    AutosaveSplit f = find_autosave_data(twice);
    CHECK(f.regular == twice && f.autosave.empty() && f.warning == 1);
    // two headers in a row: strip() removes the newline the second header needs, so it is a valid block
    AutosaveSplit g = find_autosave_data("[a]\n" + H + H);
    CHECK(g.warning == 0 && !g.autosave.empty());
    CHECK(std::string(kAutosaveWarningText[1]) == "Can't read autosave from config file - autosave state corrupted");
    CHECK(std::string(kAutosaveWarningText[2]) == "Can't read autosave from config file - modifications after header");
}

void test_autosave_header_on_first_line_is_regular_text() {
    One o(BLK.substr(1));
    CHECK(o.l.report.loaded());
    CHECK(o.l.config->sections().empty());
    CHECK(o.l.warnings.size() == 1 && o.l.warnings[0] == kAutosaveWarningText[1]);
    CHECK(!o.l.autosave_found);
}

void test_autosave_no_header_but_marker_line_is_corrupt() {
    One o("[a]\nk: 1\n#*# x\n");
    CHECK(o.l.report.loaded());
    CHECK(names(*o.l.config) == (std::vector<std::string>{"a"}));
    CHECK(val(*o.l.config, "a", "k") == "1");
    CHECK(o.l.warnings.size() == 1 && o.l.warnings[0] == kAutosaveWarningText[1]);
    CHECK(o.l.autosave->sections().empty());
    CHECK(!o.l.autosave_found);
}

void test_autosave_block_loses_to_regular_value_silently() {
    One o("[a]\nk: 1\nj: 2\n" + BLK);
    CHECK(o.l.report.loaded());
    CHECK(o.l.warnings.empty());
    CHECK(names(*o.l.config) == (std::vector<std::string>{"a"}));
    CHECK(val(*o.l.config, "a", "k") == "1" && val(*o.l.config, "a", "j") == "2");
    CHECK(names(*o.l.autosave) == (std::vector<std::string>{"a"}));
    CHECK(own_options(*o.l.autosave, "a") == 0);
    CHECK(o.l.autosave_found);
}

void test_autosave_parse_error_names_top_file() {
    One o("[a]\nk: 1\n" + BLK + "#*# [t\n");
    CHECK(!o.l.report.loaded());
    CHECK(first_error(o.l) == "Source contains parsing errors: '/v/main.cfg'\n\t[line  4]: '[t\\n'");
}

void test_autosave_junk_after_block_is_a_regular_parse_error() {
    One o("[a]\nk: 1\n" + BLK + "junk\n");
    CHECK(!o.l.report.loaded());
    CHECK(first_error(o.l) == "Source contains parsing errors: '/v/main.cfg'\n\t[line  9]: 'junk\\n'");
    CHECK(o.l.warnings.size() == 1 && o.l.warnings[0] == kAutosaveWarningText[2]);
}

void test_strip_duplicates_tokenizer_cases() {
    ConfigStore st = store_of("[a]\nmy-opt: 1\nk: 2\n");
    const std::string in = "[a]\nmy-opt = 3\n  cont\nk = 4;x\n[a] junk\nk = 5\n[b]\nk: 1\n";
    const std::string want = "[a]\nmy-opt = 3\n  cont\n#k = 4;x\n[a] junk\nk = 5\n[b]\nk: 1\n";
    CHECK(strip_duplicates(in, st) == want);
    // the continuation lines of a duplicate field are commented too; blank and comment-only lines change no state
    CHECK(strip_duplicates("[a]\nk = 4\n  more\n\n  # note\n  again\nz = 1\n", st) == "[a]\n#k = 4\n#  more\n\n  # note\n#  again\nz = 1\n");
    // not a duplicate: the continuation stays
    CHECK(strip_duplicates("[a]\nz = 4\n  more\n", st) == "[a]\nz = 4\n  more\n");
}

void test_strip_duplicates_empty_section_name_tests_defaults() {
    ConfigStore st = store_of("[DEFAULT]\nd: 1\n[ ]\nq: 1\n");
    CHECK(strip_duplicates("[ ]\nd = 5\nnew = 6\n", st) == "[ ]\n#d = 5\nnew = 6\n");
    One o("[DEFAULT]\nd: 1\n[ ]\nq: 1\n" + H + "#*# [ ]\n#*# d = 5\n#*# new = 6\n");
    CHECK(o.l.report.loaded());
    CHECK(names(*o.l.config) == (std::vector<std::string>{" "}));
    CHECK(val(*o.l.config, " ", "d") == "1" && val(*o.l.config, " ", "q") == "1" && val(*o.l.config, " ", "new") == "6");
    CHECK(names(*o.l.autosave) == (std::vector<std::string>{" "}));
    CHECK(own_options(*o.l.autosave, " ") == 1);
    CHECK(val(*o.l.autosave, " ", "new") == "6");
}

void test_autosave_default_section_in_block_leaves_autosave_sections_empty() {
    One o("[a]\nj: 1\n" + H + "#*# [DEFAULT]\n#*# x = 1\n");
    CHECK(o.l.report.loaded());
    CHECK(o.l.autosave->sections().empty());
    CHECK(val(*o.l.config, "a", "x") == "1");
    CHECK(o.l.config->defaults().opts.size() == 1);
}

void test_autosave_default_plus_section_in_block() {
    One o("[a]\nj: 1\n[b]\nm: 1\n" + H + "#*# [DEFAULT]\n#*# x = 1\n#*# [a]\n#*# k = 9\n");
    CHECK(o.l.report.loaded());
    CHECK(o.l.warnings.empty());
    CHECK(names(*o.l.autosave) == (std::vector<std::string>{"a"}));
    std::vector<std::string_view> opts;
    o.l.autosave->options("a", opts);
    CHECK(opts.size() == 2 && opts[0] == "k" && opts[1] == "x");
    CHECK(val(*o.l.config, "b", "x") == "1");
    CHECK(val(*o.l.config, "a", "k") == "9");
    CHECK(o.l.config->defaults().opts.size() == 1);
}

}  // namespace cfgt
