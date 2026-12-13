// SPDX-License-Identifier: GPL-3.0-only
// parse_cli (contract 4.6, D17; run; PC only): the flag parser of kc_run, without nlohmann so that kc_p4_tests links and tests it. The flag loop is the
// one kc_run_main.cpp held in plan 2 (value flags, the --dict forms, --max-virtual-s finite and >= 0) plus --mode, --channels and the duplicate --dict
// rule. See run.h.
#include <ph/kc/run.h>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

namespace ph::kc {

namespace {

// the channel keys --channels accepts (contract 4.6)
bool known_channel(const std::string& t) {
    for (const char* k : {"m", "m2", "k", "s", "e", "t", "cfg", "obj"})
        if (t == k) return true;
    return false;
}

}  // namespace

int parse_cli(const std::vector<std::string>& args, CliArgs& out, std::string& err) {
    out = CliArgs();
    err.clear();
    auto usage = [&](const std::string& why) {
        err = why;
        return 2;
    };

    // --list-labels needs no other flag and is decided before any other flag is looked at
    for (const std::string& a : args) {
        if (a == "--list-labels") {
            out.list_labels = true;
            return 0;
        }
    }

    bool have_pi = false, have_out = false, have_channels = false;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        auto value = [&](std::string& dst) {
            if (i + 1 >= args.size()) return false;
            dst = args[++i];
            return true;
        };
        if (a == "--pi") {
            if (!value(out.pi)) return usage("--pi needs a value");
            have_pi = true;
        } else if (a == "--out") {
            if (!value(out.out)) return usage("--out needs a value");
            have_out = true;
        } else if (a == "--scenario") {
            if (!value(out.scenario)) return usage("--scenario needs a value");
        } else if (a == "--inputs") {
            if (!value(out.inputs)) return usage("--inputs needs a value");
        } else if (a == "--mode") {
            if (!value(out.mode)) return usage("--mode needs a value");
            if (out.mode != "config" && out.mode != "run") return usage("--mode must be config or run: " + out.mode);
        } else if (a == "--channels") {
            if (!value(out.channels)) return usage("--channels needs a value");
            have_channels = true;
        } else if (a == "--dict") {
            std::string v;
            if (!value(v)) return usage("--dict needs a value");
            // <mcu>=<file> names an MCU by its config name: "mcu" is the main MCU (the key "", the same as a plain --dict <file>), any other name is the
            // section [mcu <name>] (run_config_phase rejects a name that no MCU section of the config has); an '=' after a '/' belongs to a plain path
            std::string key, file = v;
            size_t eq = v.find('=');
            if (eq != std::string::npos && eq > 0 && v.find('/') > eq) {
                key = v.substr(0, eq);
                if (key == "mcu") key.clear();
                file = v.substr(eq + 1);
            }
            for (const auto& d : out.dicts) {
                if (d.first != key) continue;
                return usage(key.empty() ? std::string("--dict given twice for the main MCU") : "--dict given twice for MCU " + key);
            }
            out.dicts.emplace_back(key, file);
        } else if (a == "--max-virtual-s") {
            std::string v;
            if (!value(v)) return usage("--max-virtual-s needs a value");
            char* end = nullptr;
            double d = std::strtod(v.c_str(), &end);
            if (v.empty() || *end != '\0' || !std::isfinite(d) || d < 0.0) return usage("--max-virtual-s: not a number: " + v);
            out.max_virtual_s = d;
        } else {
            return usage("unknown flag " + a);
        }
    }
    if (!have_pi) return usage("--pi is required");
    if (!have_out) return usage("--out is required");
    if (out.mode == "run" && out.scenario.empty()) return usage("--mode run needs --scenario");
    if (have_channels && out.mode != "run") return usage("--channels is accepted in run mode only");
    if (have_channels) {
        // comma-separated keys; an empty token (",," or an empty list) is not a channel either
        size_t start = 0;
        for (;;) {
            size_t comma = out.channels.find(',', start);
            std::string t = out.channels.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
            if (!known_channel(t)) return usage("--channels: unknown channel " + t);
            if (comma == std::string::npos) break;
            start = comma + 1;
        }
    }
    return 0;
}

}  // namespace ph::kc
