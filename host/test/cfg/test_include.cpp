// SPDX-License-Identifier: GPL-3.0-only
#include "tests.h"
#include "testkit.h"
#include "compare.h"
#include "result_json.h"

#include "ph/cfg/diag.h"
#include "ph/cfg/loader.h"
#include "ph/cfg/vfs.h"

#include <initializer_list>
#include <string>
#include <vector>

namespace cfgt {

using namespace ph::cfg;
using nlohmann::json;

namespace {

// A MemBackend mounted at /v; put("/main.cfg", ...) is /v/main.cfg for the loader.
struct Tree {
    MemBackend mem;
    Vfs vfs;
    Tree() { vfs.mount("/v", &mem); }
    Tree& put(const std::string& p, const std::string& t) {
        mem.put(p, t);
        return *this;
    }
    Loaded load(const std::string& main = "/v/main.cfg", const Limits& lim = Limits{}) {
        LoadOptions o;
        o.limits = lim;
        return load_main_config(vfs, main, o);
    }
};

std::string val(const Loaded& l, const std::string& sec, const std::string& opt) {
    auto v = l.config->get_raw(sec, opt);
    return v ? std::string(*v) : std::string("<none>");
}

std::vector<std::string> section_names(const Loaded& l) {
    std::vector<std::string> out;
    for (const SectionRec& s : l.config->sections()) out.push_back(std::string(l.config->name_of(s)));
    return out;
}

// elementwise on purpose: comparing against a one-element std::vector<std::string> temporary trips a GCC 15 -Wfree-nonheap-object false positive
bool files_are(const Loaded& l, std::initializer_list<const char*> want) {
    const std::vector<std::string>& got = l.config->files();
    if (got.size() != want.size()) return false;
    size_t i = 0;
    for (const char* w : want)
        if (got[i++] != w) return false;
    return true;
}

size_t error_count(const Loaded& l) {
    size_t n = 0;
    for (const Diag& d : l.report.diags)
        if (d.sev == Sev::Error) ++n;
    return n;
}

const std::vector<std::string> kAllFields = {"files", "sections", "defaults", "raw_config", "autosave", "warnings"};

void replay(const std::string& file, int& exact, int& host, int& inexact) {
    auto cases = read_jsonl(std::string(vector_dir()) + "/reader/" + file);
    CHECK(!cases.empty());
    for (auto& c : cases) {
        json r = run_reader_case(c);
        Mismatch m = compare_result(c["expect"], r, kAllFields);
        switch (m.verdict) {
            case Verdict::Exact: ++exact; CHECK(true); break;
            case Verdict::HostRefused: ++host; CHECK(true); std::printf("include_vectors: %s is host-refused (%s)\n", c["id"].get<std::string>().c_str(), m.what.c_str()); break;
            case Verdict::Inexact: ++inexact; CHECK(true); break;
            case Verdict::Mismatch: std::printf("%s: %s\n", c["id"].get<std::string>().c_str(), m.what.c_str()); CHECK(false); break;
        }
    }
}

}  // namespace

void test_include_vectors() {
    int exact = 0, host = 0, inexact = 0;
    replay("include.jsonl", exact, host, inexact);
    replay("parser.jsonl", exact, host, inexact);
    std::printf("include_vectors: exact=%d host-refused=%d inexact=%d\n", exact, host, inexact);
    CHECK(exact + host + inexact >= 228);
}

void test_include_option_after_include_is_no_section_header() {
    Tree t;
    t.put("/main.cfg", "[a]\nk: 1\n[include sub.cfg]\nx: 2\n[b]\n").put("/sub.cfg", "[c]\n");
    Loaded l = t.load();
    CHECK(!l.report.loaded());
    CHECK(l.report.diags.size() == 1);
    if (l.report.diags.empty()) return;
    const Diag& d = l.report.diags[0];
    CHECK(d.code == "parse.no-section-header");
    CHECK(d.text == "File contains no section headers.\nfile: '/v/main.cfg', line: 1\n'x: 2\\n'");
    CHECK(d.klipper_first);
    CHECK(files_are(l, {"/v/main.cfg", "/v/sub.cfg"}));
    CHECK(section_names(l) == (std::vector<std::string>{"a", "c"}));
    CHECK(d.where.line == 4);  // the buffer after the include starts on true line 4
}

void test_include_diamond_reads_twice_later_wins() {
    Tree t;
    t.put("/main.cfg", "[include b.cfg]\n[include c.cfg]\n")
        .put("/b.cfg", "[include d.cfg]\n[b]\nx: 1\n")
        .put("/c.cfg", "[include d.cfg]\n[c]\nx: 2\n")
        .put("/d.cfg", "[d]\nk: 0\n");
    Loaded l = t.load();
    CHECK(l.report.loaded());
    CHECK(files_are(l, {"/v/main.cfg", "/v/b.cfg", "/v/d.cfg", "/v/c.cfg", "/v/d.cfg"}));
    CHECK(section_names(l) == (std::vector<std::string>{"d", "b", "c"}));
    // the later read overrides: main sets d.k after the first read
    Tree t2;
    t2.put("/main.cfg", "[include b.cfg]\n[include c.cfg]\n")
        .put("/b.cfg", "[include d.cfg]\n[d]\nk: from_b\n")
        .put("/c.cfg", "[include d.cfg]\n")
        .put("/d.cfg", "[d]\nk: 0\n");
    Loaded l2 = t2.load();
    CHECK(l2.report.loaded());
    CHECK(val(l2, "d", "k") == "0");  // c.cfg's second read of d.cfg wins over b.cfg's override
}

void test_include_glob_order_dash_before_dot() {
    Tree t;
    t.put("/main.cfg", "[include g/*.cfg]\n[z]\n").put("/g/a.cfg", "[a]\nv: 1\n").put("/g/a-b.cfg", "[a]\nv: 2\n");
    Loaded l = t.load();
    CHECK(l.report.loaded());
    CHECK(files_are(l, {"/v/main.cfg", "/v/g/a-b.cfg", "/v/g/a.cfg"}));
    CHECK(val(l, "a", "v") == "1");
}

void test_include_nul_in_path_is_host_refused() {  // found by the reader fuzz: Python raises ValueError for a magic pattern and says "does not exist" for a plain name
    Tree t;
    std::string main = "[include a";
    main += '\0';  // a literal "\0" would end a std::string built from a C string
    main += "*.cfg]\n[z]\ny: 1\n";
    t.put("/main.cfg", main).put("/a.cfg", "[a]\nv: 1\n");
    Loaded l = t.load();
    CHECK(!l.report.loaded());
    CHECK(l.report.diags.size() == 1);
    if (l.report.diags.empty()) return;
    CHECK(l.report.diags[0].code == "ph-nul-in-path");
    CHECK(l.report.klipper_first() == nullptr);  // host-only: no Klipper-class error to compare
    CHECK(val(l, "z", "y") == "1");              // the walk goes on after the refusal
}

void test_include_recursive_text_names_raw_filename() {
    Tree t;
    t.put("/main.cfg", "[include a.cfg]\n").put("/a.cfg", "[include main.cfg]\n");
    Loaded l = t.load();
    CHECK(l.report.diags.size() == 1);
    if (l.report.diags.empty()) return;
    CHECK(l.report.diags[0].code == "include.recursive");
    CHECK(l.report.diags[0].text == "Recursive include of config file '/v/main.cfg'");
    CHECK(files_are(l, {"/v/main.cfg", "/v/a.cfg", "/v/main.cfg"}));
    // the recursion key is the absolute normalised path, the text is the raw one
    Tree t2;
    t2.put("/main.cfg", "[include ./main.cfg]\n");
    Loaded l2 = t2.load();
    CHECK(l2.report.diags.size() == 1);
    if (!l2.report.diags.empty()) CHECK(l2.report.diags[0].text == "Recursive include of config file '/v/./main.cfg'");
}

void test_include_missing_nonmagic_is_error_but_empty_magic_is_fine() {
    Tree t;
    t.put("/main.cfg", "[include nodir/x.cfg]\n");
    Loaded l = t.load();
    CHECK(l.report.diags.size() == 1);
    if (!l.report.diags.empty()) {
        CHECK(l.report.diags[0].code == "include.missing");
        CHECK(l.report.diags[0].text == "Include file '/v/nodir/x.cfg' does not exist");
        CHECK(l.report.diags[0].where.line == 1);
    }
    Tree t2;
    t2.put("/main.cfg", "[include nodir/*.cfg]\n[a]\n");
    Loaded l2 = t2.load();
    CHECK(l2.report.diags.empty());
    CHECK(l2.report.loaded());
}

void test_include_directory_is_unable_to_open() {
    Tree t;
    t.put("/main.cfg", "[include sub]\n");
    t.mem.mkdir("/sub");
    Loaded l = t.load();
    CHECK(l.report.diags.size() == 1);
    if (l.report.diags.empty()) return;
    CHECK(l.report.diags[0].code == "file.open");
    CHECK(l.report.diags[0].text == "Unable to open config file /v/sub");
    CHECK(files_are(l, {"/v/main.cfg", "/v/sub"}));
}

void test_include_indented_header_is_continuation_text() {
    Tree t;
    t.put("/main.cfg", "[a]\nk: 1\n  [include x.cfg]\n").put("/x.cfg", "[x]\n");
    Loaded l = t.load();
    CHECK(l.report.loaded());
    CHECK(val(l, "a", "k") == "1\n[include x.cfg]");
    CHECK(files_are(l, {"/v/main.cfg"}));
    Tree t2;
    t2.put("/main.cfg", "[include  x.cfg ]\n").put("/x.cfg", "[x]\n");
    Loaded l2 = t2.load();
    CHECK(l2.report.loaded());
    CHECK(files_are(l2, {"/v/main.cfg", "/v/x.cfg"}));
}

void test_include_header_with_dotdot_goes_through_physical_resolution() {
    Tree t;
    t.put("/main.cfg", "[include sub/../x.cfg]\n").put("/x.cfg", "[x]\n").put("/sub/a.cfg", "[a]\n");
    Loaded l = t.load();
    CHECK(l.report.loaded());
    CHECK(files_are(l, {"/v/main.cfg", "/v/sub/../x.cfg"}));
    Tree t2;
    t2.put("/main.cfg", "[include nodir/../x.cfg]\n").put("/x.cfg", "[x]\n");
    Loaded l2 = t2.load();
    CHECK(l2.report.diags.size() == 1);
    if (!l2.report.diags.empty()) CHECK(l2.report.diags[0].text == "Include file '/v/nodir/../x.cfg' does not exist");
}

void test_read_universal_newlines_cr_cr_lf_is_two_newlines() {
    MemBackend m;
    m.put("/f", "[a]\r\rk: 1\r\n");
    m.put("/g", "a\rb");
    std::string d;
    CHECK(read_config_file(m, "/f", Limits{}, d) == kReadOk);
    CHECK(d == "[a]\n\nk: 1\n");
    CHECK(read_config_file(m, "/g", Limits{}, d) == kReadOk);
    CHECK(d == "a\nb");
    CHECK(read_config_file(m, "/nope", Limits{}, d) == kReadOpenFailed);
    CHECK(d.empty());
}

void test_read_invalid_utf8_is_unable_to_open() {
    Tree t;
    t.put("/main.cfg", "[a]\nk: \xFF");
    Loaded l = t.load();
    CHECK(!l.report.loaded());
    CHECK(l.report.diags.size() == 1);
    if (!l.report.diags.empty()) CHECK(l.report.diags[0].text == "Unable to open config file /v/main.cfg");
    Tree t2;
    t2.put("/main.cfg", std::string("[a]\nk: x\0y\n", 11));
    Loaded l2 = t2.load();
    CHECK(l2.report.loaded());
    CHECK(val(l2, "a", "k") == std::string("x\0y", 3));
    Tree t3;
    t3.put("/main.cfg", "[a]\nk: p\xC2\x85q\nm: 1\n");
    Loaded l3 = t3.load();
    CHECK(l3.report.loaded());
    CHECK(val(l3, "a", "k") == "p\xC2\x85q");
    CHECK(val(l3, "a", "m") == "1");
    Tree t4;
    t4.put("/main.cfg", "\xEF\xBB\xBF[a]\n");
    Loaded l4 = t4.load();
    CHECK(l4.report.diags.size() == 1);
    if (!l4.report.diags.empty()) {
        CHECK(l4.report.diags[0].code == "parse.no-section-header");
        CHECK(l4.report.diags[0].inexact);
    }
}

void test_collect_all_continues_after_missing_include() {
    Tree t;
    t.put("/main.cfg", "[include nope.cfg]\n[include ok.cfg]\n").put("/ok.cfg", "[o]\nz: 1\n");
    Loaded l = t.load();
    CHECK(error_count(l) == 1);
    CHECK(l.report.diags.size() == 1);
    if (!l.report.diags.empty()) {
        CHECK(l.report.diags[0].code == "include.missing");
        CHECK(l.report.diags[0].klipper_first);
        CHECK(l.report.klipper_first() == &l.report.diags[0]);
    }
    CHECK(val(l, "o", "z") == "1");  // the walk goes on after the missing include (R29)
    Tree t2;
    t2.put("/main.cfg", "[include nope.cfg]\n[include ok.cfg]\n").put("/ok.cfg", "x: 1\n");
    Loaded l2 = t2.load();
    CHECK(l2.report.diags.size() == 2);
    if (l2.report.diags.size() == 2) {
        CHECK(l2.report.diags[0].code == "include.missing" && l2.report.diags[0].klipper_first);
        CHECK(l2.report.diags[1].code == "parse.no-section-header" && !l2.report.diags[1].klipper_first);
    }
}

void test_limit_file_over_max_is_ph_limit_file() {
    Limits lim;
    lim.max_file_bytes = 40;
    Tree t;
    t.put("/main.cfg", "[include big.cfg]\n[a]\n").put("/big.cfg", "[b]\n" + std::string(100, 'x') + ": 1\n");
    Loaded l = t.load("/v/main.cfg", lim);
    CHECK(l.report.diags.size() == 1);
    if (!l.report.diags.empty()) {
        CHECK(l.report.diags[0].code == "ph-limit-file");
        CHECK(l.report.diags[0].klipper_text.empty());
        CHECK(l.report.diags[0].text.compare(0, 7, "[host] ") == 0);
        CHECK(!l.report.diags[0].klipper_first);
    }
    Tree t2;
    t2.put("/main.cfg", "[a]\n" + std::string(100, 'x') + ": 1\n");
    Loaded l2 = t2.load("/v/main.cfg", lim);
    CHECK(l2.report.diags.size() == 1);
    if (!l2.report.diags.empty()) CHECK(l2.report.diags[0].code == "ph-limit-file");
}

void test_limit_files_read_over_max() {
    Limits lim;
    lim.max_files_read = 3;
    Tree t;
    t.put("/main.cfg", "[include a.cfg]\n[include b.cfg]\n[include c.cfg]\n")
        .put("/a.cfg", "[a]\n").put("/b.cfg", "[b]\n").put("/c.cfg", "[c]\n");
    Loaded l = t.load("/v/main.cfg", lim);
    CHECK(l.report.diags.size() == 1);
    if (!l.report.diags.empty()) {
        CHECK(l.report.diags[0].code == "ph-limit-files");
        CHECK(l.report.diags[0].text.compare(0, 7, "[host] ") == 0);
    }
    CHECK(l.config->files().size() == 3);
}

// B1: the cap holds over a whole load, not per buffer: 3 files with 10 non-ASCII sections each (30 issues) list 16 and one summary
void test_limit_nonascii_issues_are_capped_per_load() {
    std::string bad;
    for (int i = 0; i < 10; ++i) bad += "[\xC3\xA9]\n";
    Tree t;
    t.put("/main.cfg", bad + "[include a.cfg]\n[include b.cfg]\n").put("/a.cfg", bad).put("/b.cfg", bad);
    Loaded l = t.load("/v/main.cfg");
    size_t listed = 0, summaries = 0;
    for (const Diag& d : l.report.diags) {
        if (d.code != "ph-nonascii-name") continue;
        if (d.text.find("further") != std::string::npos) ++summaries;
        else ++listed;
    }
    CHECK(listed == 16);
    CHECK(summaries == 1);
    CHECK(l.report.diags.size() == 17);
    if (!l.report.diags.empty()) {
        CHECK(l.report.diags[0].where.line == 1);  // the first issue is unchanged
        CHECK(l.report.diags[0].text == "[host] section name has a byte >= 0x80");
        CHECK(l.report.diags.back().text == "[host] 14 further ph-nonascii-name issues are not listed");
    }
}

void test_limit_include_depth_17_chain_is_ph_limit_depth() {
    Tree t;
    for (int i = 1; i <= 17; ++i) {
        std::string next = i < 17 ? "[include f" + std::to_string(i + 1) + ".cfg]\n" : "";
        t.put("/f" + std::to_string(i) + ".cfg", next + "[s" + std::to_string(i) + "]\n");
    }
    Loaded l = t.load("/v/f1.cfg");  // default limit 16
    CHECK(l.report.diags.size() == 1);
    if (!l.report.diags.empty()) {
        CHECK(l.report.diags[0].code == "ph-limit-depth");
        CHECK(l.report.diags[0].klipper_text.empty());
        CHECK(l.report.diags[0].text.compare(0, 7, "[host] ") == 0);
    }
    // 16 files deep is allowed
    Tree t16;
    for (int i = 1; i <= 16; ++i) {
        std::string next = i < 16 ? "[include f" + std::to_string(i + 1) + ".cfg]\n" : "";
        t16.put("/f" + std::to_string(i) + ".cfg", next + "[s" + std::to_string(i) + "]\n");
    }
    CHECK(t16.load("/v/f1.cfg").report.loaded());
    // lowered to 2: a main file and one include
    Limits lim;
    lim.max_include_depth = 2;
    Tree t3;
    t3.put("/main.cfg", "[include a.cfg]\n").put("/a.cfg", "[include b.cfg]\n[a]\n").put("/b.cfg", "[b]\n");
    Loaded l3 = t3.load("/v/main.cfg", lim);
    CHECK(l3.report.diags.size() == 1);
    if (!l3.report.diags.empty()) CHECK(l3.report.diags[0].code == "ph-limit-depth");
}

void test_limit_glob_matches_over_max() {
    Limits lim;
    lim.max_glob_matches = 2;
    Tree t;
    t.put("/main.cfg", "[include g/*.cfg]\n").put("/g/1.cfg", "[a]\n").put("/g/2.cfg", "[b]\n").put("/g/3.cfg", "[c]\n");
    Loaded l = t.load("/v/main.cfg", lim);
    CHECK(l.report.diags.size() == 1);
    if (!l.report.diags.empty()) {
        CHECK(l.report.diags[0].code == "ph-limit-glob");
        CHECK(l.report.diags[0].text.compare(0, 7, "[host] ") == 0);
    }
    CHECK(l.config->files().size() == 1);
}

void test_diag_klipper_first_is_first_klipper_class_error() {
    LoadReport r;
    Diag h;
    h.code = "ph-limit-line";
    h.text = "[host] x";
    r.add(h);
    CHECK(r.klipper_first() == nullptr);
    Diag w;
    w.sev = Sev::Warn;
    w.code = "w";
    w.klipper_text = "warn";
    r.add(w);
    CHECK(r.klipper_first() == nullptr);
    Diag k;
    k.code = "include.missing";
    k.klipper_text = "k1";
    k.text = "k1";
    r.add(k);
    Diag k2 = k;
    k2.klipper_text = k2.text = "k2";
    r.add(k2);
    CHECK(r.klipper_first() != nullptr && r.klipper_first()->klipper_text == "k1");
    CHECK(r.diags[2].klipper_first && !r.diags[3].klipper_first && !r.diags[0].klipper_first);
    CHECK(!r.loaded() && !r.startable());
    LoadReport only_warn;
    only_warn.add(w);
    CHECK(only_warn.loaded() && only_warn.startable());
    Diag b;
    b.sev = Sev::Block;
    b.code = "b";
    LoadReport blocked;
    blocked.add(b);
    CHECK(blocked.loaded() && !blocked.startable());
}

}  // namespace cfgt
