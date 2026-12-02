// SPDX-License-Identifier: GPL-3.0-only
// The section policy table and classify() (plan Task 12, design 11.2).
#include "tests.h"

#include "ph/cfg/loader.h"
#include "ph/cfg/policy.h"
#include "ph/cfg/vfs.h"

#include <set>
#include <string>
#include <vector>

namespace cfgt {

using namespace ph::cfg;

namespace {

const char* const kBaseline[] = {
    "printer", "stepper_x", "stepper_y", "stepper_z", "extruder", "heater_bed", "tmc2209", "probe", "output_pin", "fan", "heater_fan",
    "controller_fan", "bed_mesh", "screws_tilt_adjust", "firmware_retraction", "input_shaper", "exclude_object", "gcode_macro",
    "delayed_gcode", "mcu", "board_pins",                                                           // 21 Note
    "idle_timeout", "ratos_homing", "force_move",                                                   // 3 BlockAll
    "ratos", "named_offsets", "fastconfig", "save_variables", "pause_resume", "virtual_sdcard",     // 6 BlockPrint
    "display_status", "respond", "adxl345", "resonance_generator", "gcode_shell_command", "temperature_sensor",  // 6 Warn
    "skew_correction"};                                                                             // conditional

struct Fx {
    MemBackend mem;
    Vfs vfs;
    Loaded l;
    explicit Fx(const std::string& text) {
        vfs.mount("/v", &mem);
        mem.put("/printer.cfg", text);
        l = load_main_config(vfs, "/v/printer.cfg");
    }
};

LoadReport run(const std::string& text, const Overrides& ov = {}) {
    Fx fx(text);
    LoadReport r;
    classify(*fx.l.config, ov, r);
    return r;
}

std::vector<const Diag*> by_code(const LoadReport& r, const std::string& code) {
    std::vector<const Diag*> v;
    for (const Diag& d : r.diags)
        if (d.code == code) v.push_back(&d);
    return v;
}

}  // namespace

void test_policy_table_is_sorted_unique_and_has_37_baseline_rows() {
    for (size_t i = 1; i < kind_count(); i++) CHECK(kind_at(i - 1).kind < kind_at(i).kind);
    CHECK(sizeof(kBaseline) / sizeof(kBaseline[0]) == 37);
    int note = 0, all = 0, print = 0, warn = 0, skew = 0;
    for (const char* k : kBaseline) {
        const KindInfo* r = find_kind(k);
        CHECK(r != nullptr);
        if (!r) continue;
        CHECK(r->kind == k);
        CHECK(!r->reviewed);
        CHECK(r->reason.find("O3") != std::string_view::npos);
        if (r->kind == "skew_correction") { skew++; continue; }
        switch (r->disp) {
        case Disp::Note: note++; break;
        case Disp::BlockAll: all++; break;
        case Disp::BlockPrint: print++; break;
        case Disp::Warn: warn++; break;
        }
    }
    CHECK(note == 21);
    CHECK(all == 3);
    CHECK(print == 6);
    CHECK(warn == 6);
    CHECK(skew == 1);
    for (size_t i = 0; i < kind_count(); i++) CHECK(!kind_at(i).reviewed);  // every row, added ones too
    CHECK(find_kind("gcode_macro FOO") == find_kind("gcode_macro"));
    CHECK(find_kind("zzz") == nullptr);
}

void test_policy_unlisted_kind_is_block_print() {
    Fx fx("[zzz_unknown_kind]\na: 1\n");
    LoadReport r;
    classify(*fx.l.config, {}, r);
    auto v = by_code(r, "section.unlisted");
    CHECK(v.size() == 1);
    if (v.size() == 1) {
        CHECK(v[0]->sev == Sev::Block);
        CHECK(v[0]->text.find("no entry in the unimplemented-sections table") != std::string::npos);
        CHECK(v[0]->section == "zzz_unknown_kind");
    }
    CHECK(!r.startable());
}

void test_policy_one_diag_per_kind_with_section_count() {
    std::string t;
    for (int i = 0; i < 13; i++) t += "[gcode_macro M" + std::to_string(i) + "]\ngcode: G4\n";
    t += "[printer]\nkinematics: cartesian\n";
    LoadReport r = run(t);
    auto v = by_code(r, "section.note");
    CHECK(v.size() == 2);
    CHECK(v.size() == 2 && v[0]->text.find("gcode_macro (13 sections)") != std::string::npos);
    CHECK(v.size() == 2 && v[1]->text.find("printer (1 sections)") != std::string::npos);  // first-appearance order
    CHECK(v.size() == 2 && v[0]->section == "gcode_macro M0");
}

void test_policy_idle_timeout_is_block_all() {
    LoadReport r = run("[idle_timeout]\ntimeout: 600\n");
    auto v = by_code(r, "section.block");
    CHECK(v.size() == 1);
    CHECK(v.size() == 1 && v[0]->sev == Sev::Block);
    CHECK(find_kind("idle_timeout")->disp == Disp::BlockAll);
    CHECK(!r.startable());
}

void test_policy_skew_correction_depends_on_profile_section() {
    LoadReport a = run("[skew_correction]\n");
    CHECK(by_code(a, "section.warn").size() == 1);
    CHECK(by_code(a, "section.block").empty());
    CHECK(a.startable());
    LoadReport b = run("[skew_correction p1]\nxy_skew: 0.1\n");
    CHECK(by_code(b, "section.block").size() == 1);
    CHECK(by_code(b, "section.warn").empty());
    CHECK(!b.startable());
    LoadReport c = run("[skew_correction]\n[skew_correction p1]\nxy_skew: 0.1\n");
    CHECK(by_code(c, "section.block").size() == 1);
    CHECK(by_code(c, "section.block").size() == 1 && by_code(c, "section.block")[0]->text.find("(2 sections)") != std::string::npos);
}

void test_policy_option_row_blocks_shutdown_speed() {
    LoadReport r = run("[fan]\npin: PA1\nshutdown_speed: 0\n");
    auto v = by_code(r, "option.block");
    CHECK(v.size() == 1);
    CHECK(v.size() == 1 && v[0]->option == "shutdown_speed" && v[0]->section == "fan" && v[0]->sev == Sev::Block);
    CHECK(!r.startable());
    LoadReport h = run("[heater_bed]\nheater_pin: PA1\nshutdown_speed: 0\n");
    CHECK(by_code(h, "option.block").empty());
    CHECK(h.startable());
    LoadReport n = run("[fan]\npin: PA1\n");
    CHECK(by_code(n, "option.block").empty());
    CHECK(n.startable());
}

void test_policy_override_waives_block_but_is_reported() {
    Overrides ov;
    ov.waived["ratos"] = "test";
    LoadReport r = run("[ratos]\nx: 1\n[printer]\n", ov);
    auto v = by_code(r, "section.block");
    CHECK(v.size() == 1);
    CHECK(v.size() == 1 && v[0]->waived);
    CHECK(r.startable());
    auto u = by_code(r, "override.used");
    CHECK(u.size() == 1);
    CHECK(u.size() == 1 && u[0]->sev == Sev::Note && u[0]->text.find("ratos") != std::string::npos && u[0]->text.find("test") != std::string::npos);
    LoadReport two = run("[ratos]\n[idle_timeout]\n", ov);
    CHECK(!two.startable());  // the idle_timeout Block is not waived
    // a waiver does not cover an Error
    LoadReport e = run("[ratos]\n", ov);
    Diag err;
    err.sev = Sev::Error;
    err.code = "x";
    e.add(err);
    CHECK(!e.startable());
}

void test_policy_report_counts_unreviewed_rows() {
    LoadReport r = run("[printer]\n[stepper_x]\n[gcode_macro A]\n[gcode_macro B]\n[ratos]\n");
    auto v = by_code(r, "policy.unreviewed");
    CHECK(v.size() == 1);
    CHECK(v.size() == 1 && v[0]->sev == Sev::Note && v[0]->text.find("4 policy rows") != std::string::npos);  // four distinct kinds
    CHECK(r.diags.back().code == "policy.unreviewed");
    LoadReport z = run("");
    auto w = by_code(z, "policy.unreviewed");
    CHECK(w.size() == 1 && w[0]->text.find("0 policy rows") != std::string::npos);
}

}  // namespace cfgt
