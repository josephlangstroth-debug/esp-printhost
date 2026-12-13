// SPDX-License-Identifier: GPL-3.0-only
// kc_digest (contract section 5.3): the digest line of section 4.8 (D_pay only) for the records of an M file.
//   kc_digest --m <m.jsonl> [--class S] [--scenario <id>]
// One line per case of the file. --class S keeps the records of class S: phase R and a name in queue_step, set_next_step_dir, reset_step_clock.
// D_full and D_batch print n/a (the reference file has no clocks and no batch boundaries). Exit 0 / 2 usage / 4 malformed.
#include <ph/kc/chan_m.h>
#include <ph/kc/digest.h>
#include <ph/kc/mcu_msg.h>
#include <ph/kc/pyvlq.h>

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

int usage(const char* why) {
    if (why) std::fprintf(stderr, "kc_digest: %s\n", why);
    std::fprintf(stderr, "usage: kc_digest --m <m.jsonl> [--class S] [--scenario <id>]\n");
    return 2;
}

bool unhex(const std::string& h, std::vector<uint8_t>& out) {
    if (h.size() % 2) return false;
    auto nib = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    out.clear();
    for (size_t i = 0; i < h.size(); i += 2) {
        int hi = nib(h[i]), lo = nib(h[i + 1]);
        if (hi < 0 || lo < 0) return false;
        out.push_back(static_cast<uint8_t>(hi * 16 + lo));
    }
    return true;
}

bool is_class_s(const MRec& r) {
    return r.phase == 'R' && (r.name == "queue_step" || r.name == "set_next_step_dir" || r.name == "reset_step_clock");
}

}  // namespace

int main(int argc, char** argv) {
    std::string m_path, scenario = "unknown", cls;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        std::string* dst = a == "--m" ? &m_path : a == "--class" ? &cls : a == "--scenario" ? &scenario : nullptr;
        if (!dst) return usage(("unknown argument " + a).c_str());
        if (i + 1 >= argc) return usage((a + " needs a value").c_str());
        *dst = argv[++i];
    }
    if (m_path.empty()) return usage("--m is required");
    if (!cls.empty() && cls != "S") return usage("--class accepts only S");

    std::ifstream in(m_path, std::ios::binary);
    if (!in) return usage(("cannot read " + m_path).c_str());
    std::vector<MRec> recs;
    std::string err;
    if (!read_m_jsonl(in, recs, &err)) {
        std::fprintf(stderr, "kc_digest: %s: %s\n", m_path.c_str(), err.c_str());
        return 4;
    }

    // the message ids of queue_step and set_next_step_dir, from the first record of each name (the first VLQ of the payload)
    int32_t qs_id = -1, sd_id = -1;
    std::vector<std::vector<uint8_t>> payload(recs.size());
    for (size_t k = 0; k < recs.size(); k++) {
        if (!unhex(recs[k].bytes_hex, payload[k])) {
            std::fprintf(stderr, "kc_digest: record %zu: bad bytes field\n", k);
            return 4;
        }
        int32_t* slot = recs[k].name == "queue_step" ? &qs_id : recs[k].name == "set_next_step_dir" ? &sd_id : nullptr;
        if (slot && *slot < 0) {
            size_t pos = 0;
            int64_t id = 0;
            if (PyVlq::decode(payload[k].data(), payload[k].size(), pos, false, id)) *slot = static_cast<int32_t>(id);
        }
    }

    // one digest per case, in order of first appearance (every case of the file is listed, also one the class filter empties)
    std::vector<int64_t> order;
    std::map<int64_t, Digest> digests;
    for (const MRec& r : recs) {
        if (!digests.count(r.case_id)) {
            order.push_back(r.case_id);
            digests[r.case_id].set_tags(qs_id, sd_id);
        }
    }
    if (order.empty()) {
        order.push_back(0);
        digests[0].set_tags(qs_id, sd_id);
    }
    try {
        for (size_t k = 0; k < recs.size(); k++) {
            if (cls == "S" && !is_class_s(recs[k])) continue;
            McuMsg m;
            m.bytes = payload[k];
            digests[recs[k].case_id].add(m);
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "kc_digest: %s\n", e.what());
        return 4;
    }
    for (int64_t c : order) {
        const Digest& d = digests[c];
        std::printf("digest scenario=%s case=%lld msgs=%llu queue_step=%llu set_next_step_dir=%llu steps=%llu D_pay=%s D_full=n/a D_batch=n/a\n",
                    scenario.c_str(), static_cast<long long>(c), static_cast<unsigned long long>(d.msgs),
                    static_cast<unsigned long long>(d.queue_step), static_cast<unsigned long long>(d.set_next_step_dir),
                    static_cast<unsigned long long>(d.steps), d.d_pay_hex().c_str());
    }
    return 0;
}
