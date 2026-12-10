// SPDX-License-Identifier: GPL-3.0-only
// run_scenario (contract 4.6, D17, D22; Changes 18): the run mode of kc_run over a temp output directory. The ends and their exit codes (0 only for the
// expected end, 4 for another end or an exception, 5 for the limit), the files that follow `channels`, meta.json, the plan 2 refusals before the run, the
// cost charge per counted line and the tape's need of the main dictionary. Every case runs the config [ru_head] (run_testenv.h) with the core rows.
#include "../kctest.h"
#include "run_testenv.h"
#include <ph/kc/errors.h>
#include <ph/kc/run.h>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

namespace {

const char* const kRsFiles[] = {"m.jsonl", "m2.jsonl", "e.jsonl", "k.jsonl", "s.jsonl", "t.tape.jsonl", "settings.jsonl", "objects.jsonl", "meta.json"};

std::string make_dir() {
    std::string t = "/tmp/kc_run_scenario_XXXXXX";
    if (!mkdtemp(t.data())) throw std::runtime_error("mkdtemp failed");
    return t;
}

bool exists(const std::string& p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}

std::string slurp(const std::string& path) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return "<missing>";
    std::string s;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
    std::fclose(f);
    return s;
}

size_t lines_of(const std::string& path) {
    std::string s = slurp(path);
    size_t n = 0;
    for (char ch : s) n += (ch == '\n');
    return n;
}

struct RsNpUnit : ph::kc::Module {
    const char* class_label() const override { return "RsNpUnit"; }
};

// [rs_np]: the command T_NP, whose handler throws NotPortedError("X.y", 4) as a plan 4 shell does
ph::kc::ModulePtr rs_make_np(ph::kc::Printer& p, ph::kc::Config&) {
    p.gcode().register_command("T_NP", "Rs.np", [](ph::gc::GCodeCommand&) -> ph::gc::Step { throw ph::kc::NotPortedError("X.y", 4); });
    return std::make_shared<RsNpUnit>();
}

// One run_scenario call: the core rows and ru_add_rows (the exception test adds [rs_np] itself); scenario "t", ready_to_feed 5.0, channels m,k,e,cfg,obj,
// no dictionary (the config has no [mcu] section); a fresh temp directory that the destructor removes with every file a run may write.
struct Case {
    ph::kc::FactoryTable table;
    TestHostEnv env;
    std::string dir = make_dir();
    ph::kc::RunReport rep;
    ph::kc::RunOptions opt;
    Case() {
        ph::kc::register_core_factories(table);
        ru_add_rows(table);
        opt.scenario_id = "t";
        opt.out_dir = dir;
        opt.ready_to_feed = 5.0;
        opt.channels = "m,k,e,cfg,obj";
    }
    ~Case() {
        for (const char* f : kRsFiles) std::remove((dir + "/" + f).c_str());
        rmdir(dir.c_str());
    }
    Case(const Case&) = delete;
    Case& operator=(const Case&) = delete;
    // printer.cfg = cfg, the program as one chunk at 0.0 s after ready_to_feed, then run_scenario
    int run(const std::string& gcode, const std::string& cfg = "[ru_head]\n") {
        env.put("printer_data/config/printer.cfg", cfg);
        opt.chunks = {ph::kc::RunOptions::Chunk{0.0, gcode}};
        return run_scenario(opt, env, table, rep);
    }
};

}  // namespace

KC_TEST(p4run_scenario_eof_restart_files_and_meta) {
    Case c;
    const int rc = c.run("T_NOP\n");
    KC_CHECK_EQ(rc, 0);
    KC_CHECK_EQ(c.rep.end, std::string("eof_restart"));
    KC_CHECK_BITS_EQ(c.rep.virtual_end, 5.0);
    KC_CHECK_EQ(c.rep.n_gline, (size_t)2);
    KC_CHECK_EQ(c.rep.n_k, (size_t)4);
    const std::string n_e = std::to_string(lines_of(c.dir + "/e.jsonl"));
    const std::string n_cfg = std::to_string(lines_of(c.dir + "/settings.jsonl"));
    const std::string n_obj = std::to_string(lines_of(c.dir + "/objects.jsonl"));
    KC_CHECK_EQ(lines_of(c.dir + "/k.jsonl"), (size_t)4);
    KC_CHECK_EQ(std::to_string(c.rep.n_e), n_e);
    KC_CHECK_EQ(slurp(c.dir + "/meta.json"), "{\"scenario\":\"t\",\"mode\":\"core-run\",\"end\":\"eof_restart\",\"virtual_end\":5,\"ready_t0\":0.0,\"ready_to_feed\":5,\"n\":{\"m\":0,\"m2\":0,\"e\":" +
                                                 n_e + ",\"k\":4,\"s\":0,\"t\":0,\"cfg\":" + n_cfg + ",\"obj\":" + n_obj + ",\"gline\":2}}\n");
    CHECK(exists(c.dir + "/m.jsonl") && !exists(c.dir + "/m2.jsonl"));
    CHECK(!exists(c.dir + "/s.jsonl") && !exists(c.dir + "/t.tape.jsonl"));   // not listed
}

KC_TEST(p4run_scenario_channels_select_files) {
    Case c;
    c.opt.channels = "k";
    KC_CHECK_EQ(c.run("T_NOP\n"), 0);
    CHECK(exists(c.dir + "/k.jsonl") && exists(c.dir + "/meta.json"));
    CHECK(!exists(c.dir + "/e.jsonl") && !exists(c.dir + "/m.jsonl") && !exists(c.dir + "/settings.jsonl") && !exists(c.dir + "/objects.jsonl"));
}

KC_TEST(p4run_scenario_error_exit_expected_and_mismatch) {
    Case c;
    c.opt.expect_end = "error_exit";
    const int rc = c.run("T_BAD\n");
    KC_CHECK_EQ(rc, 0);
    KC_CHECK_EQ(c.rep.end, std::string("error_exit"));
    Case c2;                                       // the same feed, expect_end eof_restart: it ended otherwise, so exit 4 with the files written
    const int rc2 = c2.run("T_BAD\n");
    KC_CHECK_EQ(rc2, 4);
    CHECK(exists(c2.dir + "/meta.json"));
    KC_CHECK_EQ(c2.rep.end, std::string("error_exit"));
    CHECK(slurp(c2.dir + "/meta.json").find("\"end\":\"error_exit\"") != std::string::npos);
}

KC_TEST(p4run_scenario_limit_exit_5) {
    Case c;
    c.opt.max_virtual_s = 3.0;                     // the feed arrives at 5.0
    const int rc = c.run("T_NOP\n");
    KC_CHECK_EQ(rc, 5);
    KC_CHECK_EQ(c.rep.end, std::string("limit"));
    CHECK(!exists(c.dir + "/meta.json"));
    for (const char* f : kRsFiles) CHECK(!exists(c.dir + "/" + f));
}

KC_TEST(p4run_scenario_refusals_before_run) {   // the plan 2 refusals of run_config_phase (core_run_load_failed_exit_3 and the dictionary refusals)
    Case c3;
    const int rc3 = run_scenario(c3.opt, c3.env, c3.table, c3.rep);   // no printer.cfg in the tree
    KC_CHECK_EQ(rc3, 3);
    CHECK(!c3.rep.diags.empty());
    if (!c3.rep.diags.empty()) KC_CHECK_EQ(c3.rep.diags[0], std::string("Unable to open config file /home/pi/printer_data/config/printer.cfg"));
    for (const char* f : kRsFiles) CHECK(!exists(c3.dir + "/" + f));
    Case c;
    c.opt.dictionary_json["rpi"] = "{}";           // with a config that has no MCU section at all
    const int rc2 = c.run("T_NOP\n");
    KC_CHECK_EQ(rc2, 2);
    CHECK(!c.rep.diags.empty() && c.rep.diags.front().rfind("dictionary 'rpi': ", 0) == 0);
    CHECK(!exists(c.dir + "/meta.json"));
}

KC_TEST(p4run_scenario_cost_charge_before_handler) {   // VTB 6: two counted lines (T_NOP and the EOF tail), two charges
    Case c;
    c.opt.cost_per_command_ms = 2.0;
    KC_CHECK_EQ(c.run("T_NOP\n"), 0);
    double e = 5.0;
    e = e + 2.0 / 1000.0;
    e = e + 2.0 / 1000.0;
    KC_CHECK_BITS_EQ(c.rep.virtual_end, e);
}

KC_TEST(p4run_scenario_exception_is_exit_4_with_text) {
    Case c;
    c.table.add({"rs_np", ph::kc::UnitStatus::Implemented, rs_make_np, nullptr, "RsNp"});
    const int rc = c.run("T_NP\n", "[ru_head]\n[rs_np]\n");   // a handler throws NotPortedError("X.y", 4)
    KC_CHECK_EQ(rc, 4);
    CHECK(c.rep.end.empty());
    CHECK(!c.rep.diags.empty());
    if (!c.rep.diags.empty()) KC_CHECK_EQ(c.rep.diags.front(), std::string("X.y: plan 4"));
    CHECK(!exists(c.dir + "/meta.json"));
    for (const char* f : kRsFiles) CHECK(!exists(c.dir + "/" + f));
}

KC_TEST(p4run_scenario_tape_needs_main_dictionary) {
    Case c;
    c.opt.channels = "t";                          // dictionary_json stays empty
    const int rc = c.run("T_NOP\n");
    KC_CHECK_EQ(rc, 2);
    CHECK(!c.rep.diags.empty());
    if (!c.rep.diags.empty()) KC_CHECK_EQ(c.rep.diags.front(), std::string("channel t needs the main dictionary"));
    CHECK(!exists(c.dir + "/meta.json"));
}
