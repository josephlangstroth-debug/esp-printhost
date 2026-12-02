// SPDX-License-Identifier: GPL-3.0-only
#include "tests.h"
#include "testkit.h"
#include "result_json.h"

#include "ph/cfg/autosave.h"
#include "ph/cfg/loader.h"
#include "ph/cfg/save.h"
#include "ph/cfg/vfs.h"

#include <memory>
#include <string>
#include <vector>

namespace cfgt {

using namespace ph::cfg;
using nlohmann::json;

namespace {

const std::string H(kAutosaveHeader);
const FixedClock kClock("-20260101_120000");

struct Fx {
    MemBackend mem;
    Vfs vfs;
    Loaded l;
    std::unique_ptr<AutoSave> as;
    explicit Fx(const std::string& top, const std::vector<std::pair<std::string, std::string>>& more = {}) {
        vfs.mount("/v", &mem, &mem);
        mem.put("/printer.cfg", top);
        for (const auto& f : more) mem.put(f.first, f.second);
        l = load_main_config(vfs, "/v/printer.cfg");
        CHECK(l.report.loaded());
        as.reset(new AutoSave(*l.autosave));
    }
    SavePlan plan(const char* main = "/v/printer.cfg") { return as->plan(main, vfs, kClock, Limits{}); }
    std::string text(const std::string& rel) {
        std::string d;
        if (mem.read(rel, d, size_t(1) << 24) != kFsOk) return "<missing>";
        return d;
    }
};

// A sink that makes the n-th mutating call fail (it does not run it).
class FailingSink : public FileSink {
 public:
    FailingSink(FileSink& m, int fail_at) : m_(m), fail_at_(fail_at) {}
    int write_replace(std::string_view p, std::string_view d) override { return tick() ? kFsIo : m_.write_replace(p, d); }
    int copy(std::string_view a, std::string_view b) override { return tick() ? kFsIo : m_.copy(a, b); }
    int rename(std::string_view a, std::string_view b) override { return tick() ? kFsIo : m_.rename(a, b); }
    int remove(std::string_view p) override { return tick() ? kFsIo : m_.remove(p); }

 private:
    bool tick() { return ++n_ == fail_at_; }
    FileSink& m_;
    int fail_at_, n_ = 0;
};

}  // namespace

void test_save_vectors() {
    auto cases = read_jsonl(std::string(vector_dir()) + "/unit/save.jsonl");
    CHECK(cases.size() >= 120);
    int bad = 0;
    for (const json& c : cases) {
        json got = run_save_case(c);
        const json& exp = c["expect"];
        for (const char* part : {"ok", "error", "set_results", "pending", "files", "restart"}) {
            if (got[part] == exp[part]) {
                CHECK(true);
                continue;
            }
            CHECK(false);
            if (++bad <= 10) std::printf("  case %s, %s\n    expected %s\n    got      %s\n", c["id"].get<std::string>().c_str(), part,
                                         exp[part].dump().c_str(), got[part].dump().c_str());
        }
        for (const char* part : {"ok", "sections", "defaults"}) {
            if (got["reload"][part] == exp["reload"][part]) {
                CHECK(true);
                continue;
            }
            CHECK(false);
            if (++bad <= 10) std::printf("  case %s, reload.%s\n    expected %s\n    got      %s\n", c["id"].get<std::string>().c_str(), part,
                                         exp["reload"][part].dump().c_str(), got["reload"][part].dump().c_str());
        }
        if (!exp["reload"]["ok"].get<bool>()) {  // a file that Klipper cannot read back: the same error class and text
            const json& ee = exp["reload"]["error"];
            const json& ge = got["reload"]["error"];
            const bool same = ge.is_object() && ge["class"] == ee["class"] && ge["text"] == ee["text"];
            CHECK(same);
            if (!same && ++bad <= 10) std::printf("  case %s, reload.error\n    expected %s\n    got      %s\n", c["id"].get<std::string>().c_str(), ee.dump().c_str(), ge.dump().c_str());
        }
    }
}

void test_save_noop_when_no_autosave_sections() {
    Fx fx("[a]\nx = 1\n");
    SavePlan p = fx.plan();
    CHECK(!p.ok && p.noop);
    CHECK(fx.as->apply(p, fx.mem) != 0);
    fx.as->set("a", "k", "1");
    fx.as->remove_section("a");
    CHECK(fx.plan().noop);
    // a state that only has [DEFAULT] options has no sections either
    Fx d("[a]\nx = 1\n" + H + "#*# [DEFAULT]\n#*# d = 1\n");
    CHECK(d.plan().noop);
}

void test_save_strip_duplicates_in_top_file_only() {
    Fx fx("[include inc.cfg]\n[a]\nk = 1\nm = 2\n", {{"/inc.cfg", "[b]\nq = 1\n"}});
    fx.as->set("a", "k", "9");
    fx.as->set("b", "z", "9");
    SavePlan p = fx.plan();
    CHECK(p.ok);
    CHECK(p.new_text.find("[include inc.cfg]\n[a]\n#k = 1\nm = 2\n\n#*# <") == 0);
    CHECK(fx.text("/inc.cfg") == "[b]\nq = 1\n");
    CHECK(fx.as->apply(p, fx.vfs) == 0);
    CHECK(fx.text("/inc.cfg") == "[b]\nq = 1\n");
    CHECK(fx.text("/printer-20260101_120000.cfg") == "[include inc.cfg]\n[a]\nk = 1\nm = 2\n");
}

void test_save_conflict_with_included_value_text() {
    Fx fx("[include inc.cfg]\n", {{"/inc.cfg", "[a]\nk = 1\n"}});
    fx.as->set("a", "k", "9");
    SavePlan p = fx.plan();
    CHECK(!p.ok && !p.noop);
    CHECK(p.error.klipper_text == "SAVE_CONFIG section 'a' option 'k' conflicts with included value");
    CHECK(p.error.code == "save.conflict");
    // a [DEFAULT] option of the autosave state counts for every autosave section
    Fx d("[include inc.cfg]\n" + H + "#*# [DEFAULT]\n#*# d = 1\n#*#\n#*# [a]\n#*# k = 2\n", {{"/inc.cfg", "[a]\nd = 5\n"}});
    d.as->set("a", "m", "3");
    SavePlan q = d.plan();
    CHECK(q.error.klipper_text == "SAVE_CONFIG section 'a' option 'd' conflicts with included value");
}

void test_save_corrupt_existing_autosave_text() {
    Fx fx("[a]\nx = 1\n" + H + "#*# [a]\n#*# k = 9\n" + H + "#*# [b]\n#*# q = 1\n");
    fx.as->set("a", "m", "2");
    SavePlan p = fx.plan();
    CHECK(!p.ok);
    CHECK(p.error.klipper_text == "Existing config autosave is corrupted. Can't complete SAVE_CONFIG");
    CHECK(p.error.code == "save.corrupt");
}

void test_save_unable_to_read_main_text() {
    Fx fx("[a]\nx = 1\n");
    fx.as->set("a", "k", "1");
    fx.mem.remove("/printer.cfg");
    SavePlan p = fx.plan();
    CHECK(!p.ok && p.error.klipper_text == "Unable to read existing config on SAVE_CONFIG");
}

void test_save_unable_to_parse_after_merge_text() {
    Fx fx("[include inc.cfg]\n[a]\nx = 1\n", {{"/inc.cfg", "[b]\nq = 1\n"}});
    fx.as->set("a", "k", "1");
    fx.mem.remove("/inc.cfg");
    SavePlan p = fx.plan();
    CHECK(!p.ok && p.error.klipper_text == "Unable to parse existing config on SAVE_CONFIG");
    CHECK(p.error.code == "save.unparsable");
}

void test_save_backup_and_temp_names_for_cfg_and_other_names() {
    Fx fx("[a]\nx = 1\n");
    fx.as->set("a", "k", "1");
    SavePlan p = fx.plan();
    CHECK(p.ok);
    CHECK(p.main_name == "/v/printer.cfg");
    CHECK(p.backup_name == "/v/printer-20260101_120000.cfg");
    CHECK(p.temp_name == "/v/printer_autosave.cfg");
    Fx o("[a]\nx = 1\n");
    o.mem.put("/printer.conf", "[a]\nx = 1\n");
    o.as->set("a", "k", "1");
    SavePlan q = o.plan("/v/printer.conf");
    CHECK(q.ok);
    CHECK(q.backup_name == "/v/printer.conf-20260101_120000");
    CHECK(q.temp_name == "/v/printer.conf_autosave");
}

void test_save_blank_lines_become_bare_marker() {
    Fx fx("[a]\nx = 1\n");
    fx.as->set("a", "k", "a\n\nb");
    SavePlan p = fx.plan();
    CHECK(p.ok);
    CHECK(p.new_text.find("#*# k = a\n#*#\n#*# \tb\n") != std::string::npos);
}

void test_save_multiline_value_uses_tab_continuation() {
    Fx fx("[a]\nx = 1\n");
    fx.as->set("a", "k", "l1\nl2");
    SavePlan p = fx.plan();
    CHECK(p.ok);
    CHECK(p.new_text == "[a]\nx = 1" + std::string("\n") + H.substr(0, H.size() - 1) + "\n#*# [a]\n#*# k = l1\n#*# \tl2\n");
    // and it reads back as the same value
    Fx r(p.new_text);
    auto v = r.l.autosave->get_raw("a", "k");
    CHECK(v && *v == "l1\nl2");
}

void test_save_seq_clock_names_by_scanning_backups() {
    SeqClock seq;
    MemBackend m;
    m.put("/printer.cfg", "x");
    CHECK(seq.stamp(m, "/printer.cfg") == "-seq000001");
    m.put("/printer-seq000002.cfg", "x");
    m.put("/printer-seq000010.cfg", "x");
    m.put("/printer-seq000011.txt", "x");
    m.put("/other-seq000099.cfg", "x");
    m.put("/printer-seqabc.cfg", "x");
    CHECK(seq.stamp(m, "/printer.cfg") == "-seq000011");
    // a main file without the .cfg suffix numbers its own backups
    m.put("/printer.conf", "x");
    CHECK(seq.stamp(m, "/printer.conf") == "-seq000001");
    m.put("/printer.conf-seq000004", "x");
    CHECK(seq.stamp(m, "/printer.conf") == "-seq000005");
    // the backups sit next to the main file
    m.mkdir("/sub");
    m.put("/sub/p.cfg", "x");
    CHECK(seq.stamp(m, "/sub/p.cfg") == "-seq000001");
    Fx fx("[a]\nx = 1\n", {{"/printer-seq000002.cfg", "old"}});
    fx.as->set("a", "k", "1");
    SeqClock sc;
    SavePlan p = fx.as->plan("/v/printer.cfg", fx.vfs, sc, Limits{});
    CHECK(p.ok && p.backup_name == "/v/printer-seq000003.cfg");
}

void test_save_apply_final_state_equals_klipper() {
    Fx fx("[a]\nx = 1\n");
    fx.as->set("a", "k", "1");
    SavePlan p = fx.plan();
    CHECK(fx.as->apply(p, fx.vfs) == 0);
    CHECK(fx.text("/printer.cfg") == p.new_text);
    CHECK(fx.text("/printer-20260101_120000.cfg") == "[a]\nx = 1\n");
    CHECK(fx.text("/printer_autosave.cfg") == "<missing>");
    // an existing backup of the same second is replaced, as os.rename does
    Fx e("[a]\nx = 1\n", {{"/printer-20260101_120000.cfg", "older"}});
    e.as->set("a", "k", "1");
    SavePlan q = e.plan();
    CHECK(e.as->apply(q, e.vfs) == 0);
    CHECK(e.text("/printer-20260101_120000.cfg") == "[a]\nx = 1\n");
}

void test_save_apply_power_cut_old_or_new() {
    const std::string old_text = "[a]\nx = 1\n";
    for (int n = 1; n <= 3; ++n) {
        Fx fx(old_text);
        fx.as->set("a", "k", "1");
        SavePlan p = fx.plan();
        FailingSink sink(fx.vfs, n);
        CHECK(fx.as->apply(p, sink) != 0);
        const std::string now = fx.text("/printer.cfg");
        CHECK(now == old_text || now == p.new_text);
    }
    // no failure: the new text
    Fx ok(old_text);
    ok.as->set("a", "k", "1");
    SavePlan p = ok.plan();
    FailingSink never(ok.vfs, 0);
    CHECK(ok.as->apply(p, never) == 0);
    CHECK(ok.text("/printer.cfg") == p.new_text);
}

void test_autosave_set_default_section_refused() {
    Fx fx("[a]\nx = 1\n");
    CHECK(fx.as->set("DEFAULT", "k", "1") == -1);
    CHECK(fx.as->state().sections().empty());
    CHECK(fx.as->state().defaults().opts.empty());
    CHECK(!fx.as->pending().pending && fx.as->pending().items.empty());
}

void test_autosave_set_lowercases_option_and_keeps_section() {
    Fx fx("[a]\nx = 1\n");
    CHECK(fx.as->set("Gcode_Macro X", "Rotation_Distance", "33") == 0);
    CHECK(fx.as->state().has_section("Gcode_Macro X"));
    CHECK(!fx.as->state().has_section("gcode_macro x"));
    auto v = fx.as->state().get_raw("Gcode_Macro X", "rotation_distance");
    CHECK(v && *v == "33");
    CHECK(fx.as->pending().items.size() == 1);
    CHECK(fx.as->pending().items[0].second->at(0).first == "Rotation_Distance");  // the pending item keeps the key as given
    CHECK(fx.as->set("a", "Dä", "1") == -3);  // non-ASCII option name: not lower-cased like Python, refused
    CHECK(!fx.as->state().has_section("a"));
}

void test_autosave_pending_status_shapes() {
    Fx fx("[a]\nx = 1\n");
    CHECK(!fx.as->pending().pending);
    fx.as->set("b", "k", "1");
    fx.as->set("a", "k", "2");
    fx.as->set("b", "m", "3");
    fx.as->set("b", "k", "4");
    PendingStatus s = fx.as->pending();
    CHECK(s.pending && s.items.size() == 2);
    CHECK(s.items[0].first == "b" && s.items[1].first == "a");
    CHECK(s.items[0].second->size() == 2 && (*s.items[0].second)[0] == std::make_pair(std::string("k"), std::string("4")));
    fx.as->remove_section("b");  // existing in the state: None, keeps its position
    s = fx.as->pending();
    CHECK(s.items.size() == 2 && s.items[0].first == "b" && !s.items[0].second);
    fx.as->set("b", "z", "5");  // None starts over in the same position
    s = fx.as->pending();
    CHECK(s.items[0].first == "b" && s.items[0].second && s.items[0].second->size() == 1);
    fx.as->remove_section("missing");  // neither in the state nor pending: nothing
    CHECK(fx.as->pending().items.size() == 2);
    fx.as->remove_section("b");
    fx.as->remove_section("b");  // pending as None and not in the state: nothing more
    CHECK(fx.as->pending().items.size() == 2 && !fx.as->pending().items[0].second);
    // a section that only came from the loaded block is removed from the state and shown as None
    Fx blk("[a]\nx = 1\n" + H + "#*# [c]\n#*# k = 1\n");
    blk.as->remove_section("c");
    CHECK(blk.as->pending().items.size() == 1 && !blk.as->pending().items[0].second);
}

void test_store_write_config_string_default_first_and_tab_continuation() {
    ConfigStore st;
    uint16_t f = st.add_file("x");
    SectionRec& s = st.open_section("b", Origin{f, 1});
    st.set_value(s, "k", "l1\nl2", Origin{f, 1});
    SectionRec& d = st.open_section("DEFAULT", Origin{f, 1});
    st.set_value(d, "dd", "1", Origin{f, 1});
    SectionRec& a = st.open_section("a", Origin{f, 1});
    st.set_value(a, "z", "", Origin{f, 1});
    CHECK(st.write_config_string() == "[DEFAULT]\ndd = 1\n\n[b]\nk = l1\n\tl2\n\n[a]\nz =");  // str.strip() takes the trailing space of "z = " as well
    CHECK(st.add_section("c") && !st.add_section("c") && !st.add_section("DEFAULT"));
    CHECK(st.remove_section("b") && !st.remove_section("b"));
    CHECK(st.write_config_string() == "[DEFAULT]\ndd = 1\n\n[a]\nz = \n\n[c]");
    ConfigStore empty;
    CHECK(empty.write_config_string() == "");
}

}  // namespace cfgt
