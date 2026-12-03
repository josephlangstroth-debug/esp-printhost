// SPDX-License-Identifier: GPL-3.0-only
// kc_replay (contract section 5.3): replay a tape against the vendored chelper code and write the M records / the digest lines.
//   kc_replay --tape <file> [--out <dir>] [--dict <dictionary.json>] [--digest] [--allow-errorf] [--allow-dict-mismatch]
// Exit 0 ok; 1 errorf from the vendored code; 2 usage; 3 a row outside the replay set; 4 malformed tape or dict_sha256 difference.
// stderr ends with "errorf=<n>".
#include <ph/kc/chan_m.h>
#include <ph/kc/dictionary.h>
#include <ph/kc/replay.h>
#include <ph/kc/sha256.h>

#if __has_include("skr2_dict.h")
#include "skr2_dict.h"
#else
#error "generate with: python3 -I host/tools/kc_gen_dict.py <klipper.dict>"
#endif

#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

using namespace ph::kc;

namespace {

int usage(const char* why) {
    if (why) std::fprintf(stderr, "kc_replay: %s\n", why);
    std::fprintf(stderr, "usage: kc_replay --tape <file> [--out <dir>] [--dict <dictionary.json>] [--digest] [--allow-errorf] [--allow-dict-mismatch]\n");
    std::fprintf(stderr, "errorf=0\n");
    return 2;
}

bool read_file(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    std::string tape_path, out_dir, dict_path;
    bool want_digest = false, allow_errorf = false, allow_dict_mismatch = false;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        auto value = [&](std::string& dst) {
            if (i + 1 >= argc) return false;
            dst = argv[++i];
            return true;
        };
        if (a == "--tape") { if (!value(tape_path)) return usage("--tape needs a file"); }
        else if (a == "--out") { if (!value(out_dir)) return usage("--out needs a directory"); }
        else if (a == "--dict") { if (!value(dict_path)) return usage("--dict needs a file"); }
        else if (a == "--digest") want_digest = true;
        else if (a == "--allow-errorf") allow_errorf = true;
        else if (a == "--allow-dict-mismatch") allow_dict_mismatch = true;
        else return usage(("unknown argument " + a).c_str());
    }
    if (tape_path.empty()) return usage("--tape is required");

    // the dictionary in use and the SHA-256 of its file bytes (never of a re-serialisation)
    std::string dict_json, dict_hash;
    if (dict_path.empty()) {
        dict_json = testdata::kSkr2DictJson;
        dict_hash = testdata::kSkr2DictSha256Hex;
    } else {
        if (!read_file(dict_path, dict_json)) return usage(("cannot read " + dict_path).c_str());
        dict_hash = sha256_hex(dict_json.data(), dict_json.size());
    }
    Dictionary dict;
    std::string derr;
    if (!dict.load_json(dict_json, &derr)) return usage(("bad dictionary: " + derr).c_str());

    std::ifstream tape(tape_path, std::ios::binary);
    if (!tape) return usage(("cannot read " + tape_path).c_str());

    // the header, read here for the scenario id and the dict_sha256 report; replay_tape reads it again and judges it
    std::string scenario = "unknown";
    {
        std::string line;
        std::getline(tape, line);
        nlohmann::json hdr = nlohmann::json::parse(line, nullptr, false);
        if (hdr.is_object()) {
            if (hdr.contains("scenario") && hdr["scenario"].is_string()) scenario = hdr["scenario"].get<std::string>();
            if (hdr.contains("dict_sha256") && hdr["dict_sha256"].is_string())
                std::fprintf(stderr, "dict_sha256=%s\n", hdr["dict_sha256"].get<std::string>() == dict_hash ? "ok" : "differs");
        }
        tape.clear();
        tape.seekg(0);
    }

    RecordingSink sink(true);
    Digest dg;
    ReplayOptions opt;
    opt.allow_errorf = allow_errorf;
    opt.dict_sha256_hex = allow_dict_mismatch ? std::string() : dict_hash;
    if (want_digest) {
        opt.on_case_done = [&](int64_t case_id, const Digest& d) {
            std::printf("digest scenario=%s case=%lld msgs=%llu queue_step=%llu set_next_step_dir=%llu steps=%llu D_pay=%s D_full=%s D_batch=%s\n",
                        scenario.c_str(), static_cast<long long>(case_id), static_cast<unsigned long long>(d.msgs),
                        static_cast<unsigned long long>(d.queue_step), static_cast<unsigned long long>(d.set_next_step_dir),
                        static_cast<unsigned long long>(d.steps), d.d_pay_hex().c_str(), d.d_full_hex().c_str(), d.d_batch_hex().c_str());
        };
    }

    ReplayResult res = replay_tape(tape, sink, &dg, opt);
    std::fflush(stdout);
    int code = res.exit_code;
    if (!res.ok) std::fprintf(stderr, "kc_replay: %s\n", res.error.c_str());

    // the records of a replay that ran to the end (exit 0, or 1 when errorf was reported)
    if (!out_dir.empty() && (code == 0 || code == 1)) {
        std::error_code ec;
        std::filesystem::create_directories(out_dir, ec);
        std::FILE* f = ec ? nullptr : std::fopen((out_dir + "/m.jsonl").c_str(), "wb");
        if (!f) {
            std::fprintf(stderr, "kc_replay: cannot write %s/m.jsonl\n", out_dir.c_str());
            code = 2;
        } else {
            try {
                write_m_jsonl(f, sink, dict);
            } catch (const std::exception& e) {
                std::fprintf(stderr, "kc_replay: cannot write the M records: %s\n", e.what());
                code = 4;
            }
            if (std::fclose(f) != 0 && code != 4) {
                std::fprintf(stderr, "kc_replay: write error on %s/m.jsonl\n", out_dir.c_str());
                code = 2;
            }
        }
    }
    std::fprintf(stderr, "errorf=%u\n", res.errorf_count);
    return code;
}
