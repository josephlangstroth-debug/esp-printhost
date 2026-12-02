// SPDX-License-Identifier: GPL-3.0-only
// plan_dump: characterisation of today's board plan (ph::build_board_plan) over the sample and default configurations.
//   plan_dump --docs <dir>                  prints one JSON document to stdout (nothing on stderr)
//   plan_dump --docs <dir> --check <file>   prints the first differing line and exits 1 on a difference;
//                                           "ok: <n> plans" and exit 0 otherwise; exit 2 when a file is missing.
// Plans: the *.cfg files of <dir> sorted by name, then default_printer_cfg, _tina2, _ender3.
// Reads boardcfg only; changes nothing in it. Phase 2 compares the LegacySection facade against this golden.
#include <algorithm>
#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "ph/boardcfg.h"
#include "ph/default_printer_cfg.h"
#include "ph/msgproto.h"
#include "skr_pico_dict.h"

using nlohmann::ordered_json;

static const double kClockFreq = 12000000;

static bool read_file(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

static ordered_json plan_json(const std::string& name, const std::string& text, const ph::MsgProto& mp) {
    ph::BoardPlan p = ph::build_board_plan(text, mp, kClockFreq);
    ordered_json j;
    j["name"] = name;
    j["ok"] = p.errors.empty();
    j["errors"] = p.errors;
    j["notes"] = p.notes;
    j["skipped_sections"] = std::vector<std::string>(p.skipped_sections.begin(), p.skipped_sections.end());
    j["oid_count"] = p.oid_count;
    j["cmds"] = p.cmds;
    ordered_json c;
    c["neopixels"] = p.neopixels.size();
    c["sensors"] = p.sensors.size();
    c["heaters"] = p.heaters.size();
    c["fans"] = p.fans.size();
    c["steppers"] = p.steppers.size();
    c["tmcs"] = p.tmcs.size();
    c["endstops"] = p.endstops.size();
    c["output_pins"] = p.output_pins.size();
    c["macros"] = p.macros.size();
    j["counts"] = c;
    ordered_json pins;
    pins["steppers"] = ordered_json::array();
    for (const auto& s : p.steppers)
        pins["steppers"].push_back({{"name", s.name}, {"step_pin", s.step_pin}, {"dir_pin", s.dir_pin}, {"enable_pin", s.enable_pin}});
    pins["heaters"] = ordered_json::array();
    for (const auto& h : p.heaters) pins["heaters"].push_back({{"name", h.name}, {"pin", h.out.pin}});
    pins["fans"] = ordered_json::array();
    for (const auto& f : p.fans) pins["fans"].push_back({{"name", f.name}, {"pin", f.out.pin}});
    pins["endstops"] = ordered_json::array();
    for (const auto& e : p.endstops)
        pins["endstops"].push_back({{"pin", e.pin}, {"pullup", e.pullup}, {"invert", e.invert}, {"tmc", e.tmc}});
    pins["sensors"] = ordered_json::array();
    for (const auto& s : p.sensors) pins["sensors"].push_back({{"name", s.name}, {"pin", s.pin}, {"type", s.type}});
    j["pins"] = pins;
    return j;
}

static std::vector<std::string> split_lines(const std::string& s) {
    std::vector<std::string> v;
    size_t i = 0;
    while (i <= s.size()) {
        size_t e = s.find('\n', i);
        if (e == std::string::npos) { if (i < s.size()) v.push_back(s.substr(i)); break; }
        v.push_back(s.substr(i, e - i));
        i = e + 1;
    }
    return v;
}

int main(int argc, char** argv) {
    std::string docs, check;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--docs" && i + 1 < argc) docs = argv[++i];
        else if (a == "--check" && i + 1 < argc) check = argv[++i];
        else { std::printf("usage: plan_dump --docs <dir> [--check <file>]\n"); return 2; }
    }
    if (docs.empty()) { std::printf("usage: plan_dump --docs <dir> [--check <file>]\n"); return 2; }
    ph::MsgProto mp;
    std::string err;
    if (!mp.load_dictionary(SKR_PICO_DICT, &err)) { std::printf("cannot load dictionary: %s\n", err.c_str()); return 2; }

    std::vector<std::string> files;
    if (DIR* d = opendir(docs.c_str())) {
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n.size() > 4 && n.compare(n.size() - 4, 4, ".cfg") == 0) files.push_back(n);
        }
        closedir(d);
    } else { std::printf("cannot open %s\n", docs.c_str()); return 2; }
    std::sort(files.begin(), files.end());

    ordered_json plans = ordered_json::array();
    for (const auto& n : files) {
        std::string text;
        if (!read_file(docs + "/" + n, text)) { std::printf("cannot open %s/%s\n", docs.c_str(), n.c_str()); return 2; }
        plans.push_back(plan_json("docs/configs/" + n, text, mp));
    }
    plans.push_back(plan_json("default_printer_cfg", ph::default_printer_cfg(), mp));
    plans.push_back(plan_json("default_printer_cfg_tina2", ph::default_printer_cfg_tina2(), mp));
    plans.push_back(plan_json("default_printer_cfg_ender3", ph::default_printer_cfg_ender3(), mp));

    ordered_json doc;
    doc["format"] = 1;
    doc["clock_freq"] = 12000000;
    doc["dictionary"] = "SKR_PICO_DICT";
    doc["plans"] = plans;
    std::string out = doc.dump(1) + "\n";

    if (check.empty()) { std::fwrite(out.data(), 1, out.size(), stdout); return 0; }
    std::string want;
    if (!read_file(check, want)) { std::printf("cannot open %s\n", check.c_str()); return 2; }
    if (want == out) { std::printf("ok: %zu plans\n", plans.size()); return 0; }
    auto a = split_lines(want), b = split_lines(out);
    for (size_t i = 0; i < std::max(a.size(), b.size()); i++) {
        std::string x = i < a.size() ? a[i] : "<end of file>", y = i < b.size() ? b[i] : "<end of output>";
        if (x != y) {
            std::printf("first difference at line %zu\n  golden: %s\n  actual: %s\n", i + 1, x.c_str(), y.c_str());
            return 1;
        }
    }
    std::printf("difference in line endings only\n");
    return 1;
}
