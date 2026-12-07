// SPDX-License-Identifier: GPL-3.0-only
// FixedHostEnv and run_config_phase (contract 4.7 and 4.14, Changes entry 12): the exit codes, the channel files and meta.json, the CRLF rule of review focus 1,
// and the private home of kc_run read through FixedHostEnv.
#include "../kctest.h"
#include "p3_testenv.h"
#include <ph/kc/fixed_hostenv.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/run.h>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

using namespace ph::kc;

namespace {

struct UnitA : Module {
    static constexpr const char* kLabel = "UnitA";
    const char* class_label() const override { return kLabel; }
};
struct UnitObj : Module {
    const char* class_label() const override { return "UnitObj"; }
};

ModulePtr make_a(Printer&, Config& c) {
    c.getint("x", PyVal::integer(1));
    return std::make_shared<UnitA>();
}
ModulePtr make_s(Printer&, Config& c) {   // a string option: a CR kept in the value cannot be hidden by a number parser
    c.get("s");
    return std::make_shared<UnitObj>();
}
ModulePtr make_out(Printer&, Config&) { return std::make_shared<UnitObj>(); }
ModulePtr make_p(Printer& p, Config&) {   // the ready handler pauses 5 virtual seconds
    Printer* pp = &p;
    p.register_event_handler("klippy:ready", "UnitP.ready", [pp](const EventArgs&) { pp->reactor().pause(pp->reactor().monotonic() + 5.0); });
    return std::make_shared<UnitObj>();
}

void add_rows(FactoryTable& t) {
    register_core_factories(t);
    t.add({"unit_a", UnitStatus::Implemented, make_a, nullptr, "UnitA"});
    t.add({"unit_s", UnitStatus::Implemented, make_s, nullptr, "UnitS"});
    t.add({"unit_out", UnitStatus::Out, make_out, nullptr, "UnitOut"});
    t.add({"unit_p", UnitStatus::Implemented, make_p, nullptr, "UnitP"});
}

const char* const kFiles[] = {"m.jsonl", "m2.jsonl", "e.jsonl", "k.jsonl", "settings.jsonl", "objects.jsonl", "meta.json"};

std::string make_dir() {
    std::string t = "/tmp/kc_core_run_XXXXXX";
    if (!mkdtemp(t.data())) throw std::runtime_error("mkdtemp failed");
    return t;
}

void make_path(const std::string& p) {   // mkdir -p
    for (size_t i = 1; i <= p.size(); i++)
        if (i == p.size() || p[i] == '/') mkdir(p.substr(0, i).c_str(), 0755);
}

void put_file(const std::string& path, const std::string& text) {
    make_path(path.substr(0, path.rfind('/')));
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) throw std::runtime_error("cannot write " + path);
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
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

struct Case {
    FactoryTable table;
    TestHostEnv env;
    std::string dir = make_dir();
    RunReport rep;
    RunOptions opt;
    explicit Case(const char* id = "t") {
        add_rows(table);
        opt.scenario_id = id;
        opt.out_dir = dir;
    }
    ~Case() {
        for (const char* f : kFiles) std::remove((dir + "/" + f).c_str());
        rmdir(dir.c_str());
    }
    int run(const std::string& cfg_text) {
        env.put("printer_data/config/printer.cfg", cfg_text);
        return run_config_phase(opt, env, table, rep);
    }
};

// fresh TestHostEnv, printer.cfg = text, a new out directory, run_config_phase with the table, exit 0 checked; returns the directory
std::string run_text(const std::string& text) {
    FactoryTable table;
    add_rows(table);
    TestHostEnv env;
    env.put("printer_data/config/printer.cfg", text);
    RunOptions o;
    o.scenario_id = "t";
    o.out_dir = make_dir();
    RunReport rep;
    KC_CHECK_EQ(run_config_phase(o, env, table, rep), 0);
    return o.out_dir;
}

void remove_dir(const std::string& d) {
    for (const char* f : kFiles) std::remove((d + "/" + f).c_str());
    rmdir(d.c_str());
}

}  // namespace

KC_TEST(core_run_ready_startable) {
    Case c;
    KC_CHECK_EQ(c.run("[unit_a]\nx: 2\n"), 0);
    CHECK(c.rep.loaded && c.rep.startable && c.rep.ready);
    KC_CHECK_EQ(c.rep.state, std::string(Printer::kMessageReady));
    size_t n_e = lines_of(c.dir + "/e.jsonl"), n_k = lines_of(c.dir + "/k.jsonl"), n_cfg = lines_of(c.dir + "/settings.jsonl"), n_obj = lines_of(c.dir + "/objects.jsonl");
    CHECK(n_e > 0 && n_cfg > 0 && n_obj > 0);
    KC_CHECK_EQ(n_cfg, (size_t)1);   // the one option unit_a read
    KC_CHECK_EQ(c.rep.n_e, n_e);
    KC_CHECK_EQ(c.rep.n_k, n_k);
    KC_CHECK_EQ(c.rep.n_cfg, n_cfg);
    KC_CHECK_EQ(c.rep.n_obj, n_obj);
    KC_CHECK_EQ(c.rep.n_m, (size_t)0);
    KC_CHECK_EQ(c.rep.n_m2, (size_t)0);
    KC_CHECK_EQ(slurp(c.dir + "/m.jsonl"), std::string());   // no sink: written, empty
    CHECK(!exists(c.dir + "/m2.jsonl"));
    KC_CHECK_EQ(slurp(c.dir + "/meta.json"), std::string("{\"scenario\":\"t\",\"mode\":\"core\",\"end\":\"config_done\",\"startable\":true,\"n\":{\"m\":0,\"m2\":0,\"e\":" + std::to_string(n_e) +
                ",\"k\":1,\"cfg\":" + std::to_string(n_cfg) + ",\"obj\":" + std::to_string(n_obj) + "}}\n"));
}

KC_TEST(core_run_not_startable_exit_1) {   // D33: a row with status Out is not waived
    Case c;
    KC_CHECK_EQ(c.run("[unit_out]\n"), 1);
    CHECK(c.rep.loaded && c.rep.ready && !c.rep.startable);
    for (const char* f : {"m.jsonl", "e.jsonl", "k.jsonl", "settings.jsonl", "objects.jsonl", "meta.json"}) CHECK(exists(c.dir + "/" + f));
    std::string meta = slurp(c.dir + "/meta.json");
    CHECK(meta.find("\"end\":\"config_done\",\"startable\":false,") != std::string::npos);
}

KC_TEST(core_run_load_failed_exit_3) {   // F3 2.1 failure contract
    Case c;
    KC_CHECK_EQ(run_config_phase(c.opt, c.env, c.table, c.rep), 3);   // no printer.cfg in the tree
    CHECK(!c.rep.loaded && !c.rep.diags.empty());
    if (!c.rep.diags.empty()) KC_CHECK_EQ(c.rep.diags[0], std::string("Unable to open config file /home/pi/printer_data/config/printer.cfg"));
    for (const char* f : kFiles) CHECK(!exists(c.dir + "/" + f));
}

KC_TEST(core_run_state_error_exit_4) {
    Case c;
    KC_CHECK_EQ(c.run("[unit_a]\nx: 2\n[nosuch_kind]\nq: 1\n"), 4);
    CHECK(!c.rep.ready);
    CHECK(c.rep.state.rfind("Section 'nosuch_kind' is not a valid config section\n", 0) == 0);
    std::string meta = slurp(c.dir + "/meta.json");
    CHECK(meta.find("\"end\":\"error_exit\"") != std::string::npos);
    CHECK(exists(c.dir + "/e.jsonl") && exists(c.dir + "/k.jsonl") && exists(c.dir + "/objects.jsonl"));
    KC_CHECK_EQ(slurp(c.dir + "/settings.jsonl"), std::string());   // check_unused failed: no settings
}

KC_TEST(core_run_limit_maps_to_exit_5) {   // contract 4.14, T0.13
    Case c;
    c.opt.max_virtual_s = 1.0;
    KC_CHECK_EQ(c.run("[unit_p]\n"), 5);
    for (const char* f : kFiles) CHECK(!exists(c.dir + "/" + f));
}

KC_TEST(core_run_crlf_config_equals_lf) {   // review focus 1: Klipper reads printer.cfg in text mode, so CRLF text and LF text are the same config
    const std::string lf = "# c\n[unit_s]\ns: abc\n\n", crlf = "# c\r\n[unit_s]\r\ns: abc\r\n\r\n";   // a CRLF comment line and a CRLF blank line too
    std::string d1 = run_text(lf), d2 = run_text(crlf);
    for (const char* f : {"e.jsonl", "k.jsonl", "settings.jsonl", "objects.jsonl", "meta.json"}) KC_CHECK_EQ(slurp(d1 + "/" + f), slurp(d2 + "/" + f));
    std::string st = slurp(d2 + "/settings.jsonl");
    CHECK(st.find('\r') == std::string::npos && st.find("\\r") == std::string::npos);
    CHECK(st.find("\"opt\":\"s\",\"ty\":\"str\",\"val\":\"abc\"") != std::string::npos);
    remove_dir(d1);
    remove_dir(d2);
}

KC_TEST(core_fixedhostenv_constants) {
    std::string d = make_dir();
    {
        FixedHostEnv fe(d);
        KC_CHECK_EQ(fe.home(), std::string("/home/pi"));
        std::string t = "x";
        CHECK(fe.read_proc_meminfo(t) && t.empty());
        CHECK(!fe.read_host_temperature("/x", t));
        KC_CHECK_EQ(fe.expanduser("~/a"), std::string("/home/pi/a"));
    }
    rmdir(d.c_str());
}

KC_TEST(core_fixedhostenv_symlink) {   // D34
    std::string d = make_dir();
    put_file(d + "/printer_data/config/printer.cfg", "#x\n");
    put_file(d + "/real/a.cfg", "[s]\n");
    CHECK(symlink((d + "/real").c_str(), (d + "/printer_data/config/RatOS").c_str()) == 0);
    {
        FixedHostEnv fe(d);
        std::string o;
        KC_CHECK_EQ(fe.vfs().read("/home/pi/printer_data/config/RatOS/a.cfg", o, 1 << 16), ph::cfg::kFsOk);
        KC_CHECK_EQ(o, std::string("[s]\n"));
    }
    for (const std::string& p : {d + "/printer_data/config/RatOS", d + "/printer_data/config/printer.cfg", d + "/printer_data/config", d + "/printer_data", d + "/real/a.cfg", d + "/real"}) std::remove(p.c_str());
    rmdir(d.c_str());
}

// run_config_phase over a FixedHostEnv reads printer.cfg and its includes from the private home (a file and a linked directory)
KC_TEST(core_privatehome_run_reads_included_files) {
    std::string pi = make_dir(), out = make_dir();
    put_file(pi + "/printer_data/config/printer.cfg", "[include extra.cfg]\n[include lnk/more.cfg]\n");
    put_file(pi + "/printer_data/config/extra.cfg", "[unit_a]\nx: 3\n");
    put_file(pi + "/shared/more.cfg", "[unit_s]\ns: from_link\n");
    CHECK(symlink((pi + "/shared").c_str(), (pi + "/printer_data/config/lnk").c_str()) == 0);
    int rc = -1;
    RunReport rep;
    {
        FactoryTable table;
        add_rows(table);
        FixedHostEnv fe(pi);
        RunOptions o;
        o.scenario_id = "h";
        o.out_dir = out;
        rc = run_config_phase(o, fe, table, rep);
    }
    KC_CHECK_EQ(rc, 0);
    std::string st = slurp(out + "/settings.jsonl");
    CHECK(st.find("\"sec\":\"unit_s\",\"opt\":\"s\",\"ty\":\"str\",\"val\":\"from_link\"") != std::string::npos);   // through the linked directory
    CHECK(st.find("\"sec\":\"unit_a\",\"opt\":\"x\",\"ty\":\"int\",\"val\":3") != std::string::npos);                   // from the included file
    for (const std::string& p : {pi + "/printer_data/config/lnk", pi + "/printer_data/config/printer.cfg", pi + "/printer_data/config/extra.cfg", pi + "/printer_data/config", pi + "/printer_data", pi + "/shared/more.cfg", pi + "/shared"}) std::remove(p.c_str());
    rmdir(pi.c_str());
    remove_dir(out);
}
