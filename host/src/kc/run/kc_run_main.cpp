// SPDX-License-Identifier: GPL-3.0-only
// kc_run CLI (contract 4.14): PC only, and the only file that includes nlohmann.
//   kc_run --pi <dir> --out <dir> [--scenario <scenario.json>] [--inputs <dir>] [--dict <file> | --dict <mcu>=<file>]... [--max-virtual-s F]
//   kc_run --list-labels
// Exit codes are those of run_config_phase (0, 1, 3, 4, 5) and 2 for a usage error.
#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <map>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <ph/kc/fixed_hostenv.h>
#include <ph/kc/labels.h>
#include <ph/kc/module.h>
#include <ph/kc/run.h>

using namespace ph::kc;

namespace {

int usage(const std::string& why) {
    if (!why.empty()) std::fprintf(stderr, "kc_run: %s\n", why.c_str());
    std::fprintf(stderr,
                 "usage: kc_run --pi <dir> --out <dir> [--scenario <scenario.json>] [--inputs <dir>] [--dict <file> | --dict <mcu>=<file>]... "
                 "[--max-virtual-s F]\n"
                 "       kc_run --list-labels\n");
    return 2;
}

// reads a whole file (binary); false when it cannot be opened or read (a directory included)
bool read_file(const std::string& path, std::string& out) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    out.clear();
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    bool ok = !std::ferror(f);
    std::fclose(f);
    return ok;
}

// the text up to the first newline
std::string first_line(const std::string& s) { return s.substr(0, s.find('\n')); }

// a scenario dictionary id names a file below <inputs>/dict, never a path
bool plain_id(const std::string& v) { return !v.empty() && v.find('/') == std::string::npos && v != "." && v != ".."; }

}  // namespace

int main(int argc, char** argv) {
    // --list-labels needs no other flag and is decided before any other flag is looked at
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--list-labels") == 0) {
            for (const std::string& l : all_labels()) std::printf("label %s\n", l.c_str());
            return 0;
        }
    }

    std::string pi_dir, out_dir, scenario_path, inputs_dir;
    bool have_pi = false, have_out = false, have_inputs = false;
    std::vector<std::pair<std::string, std::string>> dict_flags;     // dictionary key ("" main, else the name of [mcu <name>]) -> file, in command-line order
    double max_virtual_s = RunOptions().max_virtual_s;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto value = [&](std::string& dst) {
            if (i + 1 >= argc) return false;
            dst = argv[++i];
            return true;
        };
        if (a == "--pi") {
            if (!value(pi_dir)) return usage("--pi needs a value");
            have_pi = true;
        } else if (a == "--out") {
            if (!value(out_dir)) return usage("--out needs a value");
            have_out = true;
        } else if (a == "--scenario") {
            if (!value(scenario_path)) return usage("--scenario needs a value");
        } else if (a == "--inputs") {
            if (!value(inputs_dir)) return usage("--inputs needs a value");
            have_inputs = true;
        } else if (a == "--dict") {
            std::string v;
            if (!value(v)) return usage("--dict needs a value");
            // <mcu>=<file> names an MCU by its config name: "mcu" is the main MCU (the key "", the same as a plain --dict <file>), any other name is the
            // section [mcu <name>] (run_config_phase rejects a name that no MCU section of the config has); an '=' after a '/' belongs to a plain path
            size_t eq = v.find('=');
            if (eq != std::string::npos && eq > 0 && v.find('/') > eq) {
                std::string mcu_name = v.substr(0, eq);
                dict_flags.emplace_back(mcu_name == "mcu" ? std::string() : mcu_name, v.substr(eq + 1));
            } else {
                dict_flags.emplace_back(std::string(), v);
            }
        } else if (a == "--max-virtual-s") {
            std::string v;
            if (!value(v)) return usage("--max-virtual-s needs a value");
            char* end = nullptr;
            double d = std::strtod(v.c_str(), &end);
            if (v.empty() || *end != '\0' || !std::isfinite(d) || d < 0.0) return usage("--max-virtual-s: not a number: " + v);
            max_virtual_s = d;
        } else {
            return usage("unknown flag " + a);
        }
    }
    if (!have_pi) return usage("--pi is required");
    if (!have_out) return usage("--out is required");

    RunOptions opt;
    opt.out_dir = out_dir;
    opt.max_virtual_s = max_virtual_s;
    opt.scenario_id = "run";                                          // no scenario file: a fixed id (the contract leaves it open)

    // the --dict flags override and replace the scenario's dictionaries
    std::map<std::string, std::string> dict_files;                    // MCU key -> file path
    for (const auto& kv : dict_flags) dict_files[kv.first] = kv.second;

    if (!scenario_path.empty()) {
        std::string text;
        if (!read_file(scenario_path, text)) return usage("cannot read scenario " + scenario_path);
        nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
        if (j.is_discarded() || !j.is_object()) return usage("scenario " + scenario_path + " is not a JSON object");
        auto id = j.find("id");
        if (id == j.end() || !id->is_string()) return usage("scenario " + scenario_path + " has no id");
        opt.scenario_id = id->get<std::string>();
        const std::pair<const char*, const char*> keys[] = {{"dict", ""}, {"rpi_dict", "rpi"}};
        for (const auto& k : keys) {
            auto it = j.find(k.first);
            if (it == j.end()) continue;
            if (!it->is_string()) return usage(std::string("scenario ") + k.first + " is not a dictionary id");
            if (dict_files.count(k.second)) continue;                 // a --dict flag replaces it
            std::string name = it->get<std::string>();
            if (!plain_id(name)) return usage(std::string("scenario ") + k.first + " is not a dictionary id: " + name);
            if (!have_inputs) {
                const char* env = std::getenv("KC_INPUTS");
                if (env) inputs_dir = env;
            }
            if (inputs_dir.empty()) return usage(std::string("scenario ") + k.first + " needs --inputs or $KC_INPUTS");
            dict_files[k.second] = inputs_dir + "/dict/" + name + ".dict";
        }
    }
    for (const auto& kv : dict_files) {
        std::string bytes;
        if (!read_file(kv.second, bytes)) return usage("cannot read dictionary " + kv.second);
        opt.dictionary_json[kv.first] = std::move(bytes);
    }

    std::error_code ec;
    std::filesystem::create_directories(out_dir, ec);
    if (ec) return usage("cannot create " + out_dir + ": " + ec.message());

    FixedHostEnv env(pi_dir);
    RunReport report;
    int rc;
    try {
        rc = run_config_phase(opt, env, full_factory_table(), report);
    } catch (const std::exception& e) {
        // run_config_phase rethrows every exception of the run except the virtual time limit (early review EF2): the error end is exit 4 with the one FAIL line, never an abort
        std::string why = first_line(e.what());
        if (why.empty()) why = "unexpected exception";
        std::printf("kc_run: %s FAIL: %s\n", opt.scenario_id.c_str(), why.c_str());
        return 4;
    }

    if (rc == 2) {
        for (const std::string& d : report.diags) std::fprintf(stderr, "kc_run: %s\n", d.c_str());
        return usage(std::string());
    }
    if (rc == 0 || rc == 1) {
        std::printf("kc_run: %s config phase done: objects=%zu settings=%zu events=%zu k=%zu m=%zu m2=%zu startable=%s\n", opt.scenario_id.c_str(),
                    report.n_obj, report.n_cfg, report.n_e, report.n_k, report.n_m, report.n_m2, report.startable ? "true" : "false");
        return rc;
    }
    std::string why = first_line(report.state);
    if (why.empty() && !report.diags.empty()) why = first_line(report.diags[0]);
    if (why.empty()) why = "virtual time limit";
    std::printf("kc_run: %s FAIL: %s\n", opt.scenario_id.c_str(), why.c_str());
    return rc;
}
