// SPDX-License-Identifier: GPL-3.0-only
// kc_run CLI (contract 4.6, D17): PC only, and the only file that includes nlohmann. The flags go through parse_cli (run_cli.cpp).
//   kc_run --mode config|run --pi <dir> --out <dir> [--scenario <scenario.json>] [--inputs <dir>] [--dict <file> | --dict <mcu>=<file>]...
//          [--max-virtual-s F] [--channels <list>]
//   kc_run --list-labels
// --mode config (the default) is plan 2's behaviour: exit codes of run_config_phase (0, 1, 3, 4, 5) and 2 for a usage error. --mode run reads the run
// keys of the scenario (all validated, chunk files read, before any dictionary file is read) and calls run_scenario: exit 0, 3, 4, 5 and 2 for a usage
// error; its last stdout line is the run done line or the FAIL line of contract 4.6 (Changes 17).
#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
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
#include <ph/kc/probe_model.h>
#include <ph/kc/run.h>

using namespace ph::kc;

namespace {

int usage(const std::string& why) {
    if (!why.empty()) std::fprintf(stderr, "kc_run: %s\n", why.c_str());
    std::fprintf(stderr,
                 "usage: kc_run --mode config|run --pi <dir> --out <dir> [--scenario <scenario.json>] [--inputs <dir>] "
                 "[--dict <file> | --dict <mcu>=<file>]... [--max-virtual-s F] [--channels <list>]\n"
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

// a chunk file is a relative path below the scenario directory: not absolute, no ".." component
bool below_dir(const std::string& f) {
    if (f.empty() || f[0] == '/') return false;
    size_t at = 0;
    for (;;) {
        size_t slash = f.find('/', at);
        if (f.compare(at, slash == std::string::npos ? std::string::npos : slash - at, "..") == 0) return false;
        if (slash == std::string::npos) return true;
        at = slash + 1;
    }
}

// the parameters of each probe_surface family (contract 5.4)
struct SurfaceFamily {
    const char* name;
    SurfaceSpec::Family family;
    std::vector<std::string> params;
};
const std::vector<SurfaceFamily>& surface_families() {
    static const std::vector<SurfaceFamily> f = {{"flat", SurfaceSpec::Family::Flat, {"a"}},
                                                 {"plane", SurfaceSpec::Family::Plane, {"a", "b", "c"}},
                                                 {"bowl", SurfaceSpec::Family::Bowl, {"a", "b", "cx", "cy"}},
                                                 {"noise", SurfaceSpec::Family::Noise, {"a", "b", "c", "amp", "seed"}}};
    return f;
}

double* surface_real(SurfaceSpec& s, const std::string& n) {
    if (n == "a") return &s.a;
    if (n == "b") return &s.b;
    if (n == "c") return &s.c;
    if (n == "cx") return &s.cx;
    if (n == "cy") return &s.cy;
    return &s.amp;                                                    // the only other real of the table
}

// probe_surface (contract 5.4): the family, exactly its parameters, the reals hex strings parsed with strtod, seed an integer in 0 .. 2^63 - 1.
// Returns "" or the message, `probe_surface.<name> ...` as kc_scn words it.
std::string read_surface(const nlohmann::json& p, SurfaceSpec& s) {
    if (!p.is_object()) return "probe_surface is not an object";
    auto fam_it = p.find("family");
    if (fam_it == p.end()) return "probe_surface.family is missing";
    const SurfaceFamily* fam = nullptr;
    if (fam_it->is_string()) {
        for (const SurfaceFamily& f : surface_families())
            if (fam_it->get<std::string>() == f.name) fam = &f;
    }
    if (!fam) return "probe_surface.family must be one of flat|plane|bowl|noise";
    for (const std::string& n : fam->params)
        if (p.find(n) == p.end()) return "probe_surface." + n + " is missing (family " + fam->name + ")";
    for (auto it = p.begin(); it != p.end(); ++it) {                 // nlohmann keeps object keys sorted bytewise, the order kc_scn reports in
        if (it.key() == "family") continue;
        bool known = false;
        for (const std::string& n : fam->params) known = known || it.key() == n;
        if (!known) return "probe_surface." + it.key() + " is not a parameter of family " + fam->name;
    }
    s = SurfaceSpec();
    s.family = fam->family;
    for (const std::string& n : fam->params) {
        const nlohmann::json& v = p.at(n);
        if (n == "seed") {
            bool ok = (v.is_number_unsigned() && v.get<uint64_t>() <= UINT64_C(0x7FFFFFFFFFFFFFFF)) ||
                      (v.is_number_integer() && !v.is_number_unsigned() && v.get<int64_t>() >= 0);
            if (!ok) return "probe_surface.seed must be an integer from 0 to 2**63 - 1";
            s.seed = v.is_number_unsigned() ? v.get<uint64_t>() : static_cast<uint64_t>(v.get<int64_t>());
            continue;
        }
        // a hex string ("0x..." or "-0x..."), read whole by strtod, finite
        std::string text = v.is_string() ? v.get<std::string>() : std::string();
        size_t sign = text.rfind('-', 0) == 0 ? 1 : 0;
        char* end = nullptr;
        double d = text.compare(sign, 2, "0x") == 0 ? std::strtod(text.c_str(), &end) : 0.0;
        if (!end || *end != '\0' || !std::isfinite(d)) return "probe_surface." + n + " is not the hex text of a finite double";
        *surface_real(s, n) = d;
    }
    return std::string();
}

// The run keys of a scenario (contract 4.6): ready_to_feed, cost, chunks (each file read here, below `scn_dir`), eof_at, expect.end and probe_surface;
// a missing key keeps RunOptions' default. Returns "" or the usage message.
std::string read_run_keys(const nlohmann::json& j, const std::string& scn_dir, RunOptions& opt) {
    if (auto it = j.find("ready_to_feed"); it != j.end()) {
        if (!it->is_number() || it->get<double>() < 0.0) return "scenario ready_to_feed is not a number of seconds >= 0";
        opt.ready_to_feed = it->get<double>();
    }
    if (auto it = j.find("cost"); it != j.end()) {
        if (!it->is_object()) return "scenario cost is not an object";
        // a charge the core does not model would be ignored silently: every plan 3 scenario holds 0
        if (auto s = it->find("per_1000_steps_ms"); s != it->end() && !(s->is_number() && s->get<double>() == 0.0))
            return "scenario cost.per_1000_steps_ms must be 0";
        if (auto c = it->find("per_command_ms"); c != it->end()) {
            if (!c->is_number() || c->get<double>() < 0.0) return "scenario cost.per_command_ms is not a number >= 0";
            opt.cost_per_command_ms = c->get<double>();
        }
    }
    if (auto it = j.find("chunks"); it != j.end()) {
        if (!it->is_array()) return "scenario chunks is not a list";
        for (size_t i = 0; i < it->size(); ++i) {
            const nlohmann::json& c = (*it)[i];
            const std::string pre = "scenario chunk " + std::to_string(i);
            if (!c.is_object()) return pre + " is not an object";
            auto at = c.find("at");
            if (at == c.end() || !at->is_number() || at->get<double>() < 0.0) return pre + ": at is not a number of seconds >= 0";
            auto file = c.find("file"), gcode = c.find("gcode");
            if ((file == c.end()) == (gcode == c.end())) return pre + " must have exactly one of file or gcode";
            RunOptions::Chunk chunk{at->get<double>(), std::string()};
            if (file != c.end()) {
                if (!file->is_string() || !below_dir(file->get<std::string>())) return pre + ": file must be a path below the scenario directory";
                std::string path = scn_dir + "/" + file->get<std::string>();
                if (!read_file(path, chunk.bytes)) return "cannot read chunk file " + path;
            } else {
                if (!gcode->is_string()) return pre + ": gcode is not a string";
                chunk.bytes = gcode->get<std::string>();
            }
            opt.chunks.push_back(std::move(chunk));
        }
    }
    if (auto it = j.find("eof_at"); it != j.end() && !it->is_null()) {
        if (!it->is_number()) return "scenario eof_at is not null or a number of seconds";
        opt.eof_at = it->get<double>();
    }
    if (auto it = j.find("expect"); it != j.end()) {
        if (!it->is_object()) return "scenario expect is not an object";
        if (auto e = it->find("end"); e != it->end()) {
            std::string end = e->is_string() ? e->get<std::string>() : std::string();
            if (end != "eof_restart" && end != "error_exit" && end != "limit") return "scenario expect.end must be one of eof_restart|error_exit|limit";
            opt.expect_end = end;
        }
    }
    if (auto it = j.find("probe_surface"); it != j.end()) {
        SurfaceSpec s;
        std::string why = read_surface(*it, s);
        if (!why.empty()) return why;
        opt.probe_surface = s;
    }
    return std::string();
}

// --mode run once the options are built: run_scenario, the last stdout line and the exit code of contract 4.6 (Changes 17)
int run_mode(const RunOptions& opt, HostEnv& env) {
    RunReport report;
    int rc;
    try {
        rc = run_scenario(opt, env, full_factory_table(), report);
    } catch (const std::exception& e) {
        std::string why = first_line(e.what());
        if (why.empty()) why = "unexpected exception";
        std::printf("kc_run: %s FAIL: %s\n", opt.scenario_id.c_str(), why.c_str());
        return 4;
    }
    if (rc == 2) {
        for (const std::string& d : report.diags) std::fprintf(stderr, "kc_run: %s\n", d.c_str());
        return usage(std::string());
    }
    if (rc == 0) {
        std::printf("kc_run: %s run done: end=%s virtual_end=%.17g lines=%zu m=%zu m2=%zu s=%zu t=%zu k=%zu e=%zu\n", opt.scenario_id.c_str(),
                    report.end.c_str(), report.virtual_end, report.n_gline, report.n_m, report.n_m2, report.n_s, report.n_t, report.n_k, report.n_e);
        return 0;
    }
    std::string why;
    if (rc == 5)
        why = "virtual time limit";
    else if (report.end.empty())                                      // an exception ended the run (its text first in the diagnostics), or the load failed
        why = report.diags.empty() ? std::string("unexpected exception") : first_line(report.diags[0]);
    else if (!report.ready)
        why = first_line(report.state);
    if (why.empty()) why = "ended " + report.end + ", expected " + opt.expect_end;
    std::printf("kc_run: %s FAIL: %s\n", opt.scenario_id.c_str(), why.c_str());
    return rc;
}

}  // namespace

int main(int argc, char** argv) {
    CliArgs cli;
    std::string err;
    if (parse_cli(std::vector<std::string>(argv + 1, argv + argc), cli, err) != 0) return usage(err);
    // --list-labels needs no other flag and is decided before any other flag is looked at (parse_cli)
    if (cli.list_labels) {
        for (const std::string& l : all_labels()) std::printf("label %s\n", l.c_str());
        return 0;
    }
    const bool run = cli.mode == "run";
    std::string inputs_dir = cli.inputs;

    RunOptions opt;
    opt.out_dir = cli.out;
    opt.max_virtual_s = cli.max_virtual_s;
    opt.scenario_id = "run";                                          // no scenario file: a fixed id (the contract leaves it open)
    if (!cli.channels.empty()) opt.channels = cli.channels;

    // the --dict flags override and replace the scenario's dictionaries
    std::map<std::string, std::string> dict_files;                    // MCU key -> file path
    for (const auto& kv : cli.dicts) dict_files[kv.first] = kv.second;

    if (!cli.scenario.empty()) {
        const std::string& scenario_path = cli.scenario;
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
            if (inputs_dir.empty()) {
                const char* env = std::getenv("KC_INPUTS");
                if (env) inputs_dir = env;
            }
            if (inputs_dir.empty()) return usage(std::string("scenario ") + k.first + " needs --inputs or $KC_INPUTS");
            dict_files[k.second] = inputs_dir + "/dict/" + name + ".dict";
        }
        if (run) {
            // the whole scenario is validated (its chunk files read) before any dictionary file is read
            size_t slash = scenario_path.rfind('/');
            std::string why = read_run_keys(j, slash == std::string::npos ? std::string(".") : scenario_path.substr(0, slash), opt);
            if (!why.empty()) return usage(why);
        }
    }
    for (const auto& kv : dict_files) {
        std::string bytes;
        if (!read_file(kv.second, bytes)) return usage("cannot read dictionary " + kv.second);
        opt.dictionary_json[kv.first] = std::move(bytes);
    }

    std::error_code ec;
    std::filesystem::create_directories(opt.out_dir, ec);
    if (ec) return usage("cannot create " + opt.out_dir + ": " + ec.message());

    FixedHostEnv env(cli.pi);
    if (run) return run_mode(opt, env);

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
