// SPDX-License-Identifier: GPL-3.0-only
#include "compare.h"

namespace cfgt {

using nlohmann::json;

namespace {
Mismatch bad(const std::string& what) { return Mismatch{Verdict::Mismatch, what}; }
std::string brief(const json& j) {
    std::string s = j.dump();
    if (s.size() > 400) s = s.substr(0, 400) + "...";
    return s;
}
}  // namespace

Mismatch compare_result(const json& expected, const json& actual, const std::vector<std::string>& fields) {
    const bool exp_ok = expected["ok"].get<bool>();
    const json& err = actual["error"];
    const bool klipper_err = !err.is_null() && err["klipper"].get<bool>();
    if (exp_ok) {
        if (klipper_err) return bad("Klipper loads it, the host reports " + brief(err));
        if (!actual["host"].empty()) return Mismatch{Verdict::HostRefused, brief(actual["host"])};
        if (!actual["ok"].get<bool>()) return bad("host not ok without a reason");
        for (const std::string& f : fields) {
            if (expected[f] != actual[f]) return bad(f + " differs\n  want: " + brief(expected[f]) + "\n  got:  " + brief(actual[f]));
        }
        return Mismatch{};
    }
    if (!klipper_err) return bad("Klipper fails with " + brief(expected["error"]) + ", the host reports " + brief(err));
    if (err["class"] != expected["error"]["class"]) return bad("error class differs: want " + brief(expected["error"]["class"]) + " got " + brief(err["class"]));
    const json& ef = expected["files"];
    const json& af = actual["files"];
    if (ef.size() > af.size()) return bad("files: expected more reads than the host made");
    for (size_t i = 0; i < ef.size(); ++i)
        if (ef[i] != af[i]) return bad("files differ at " + std::to_string(i) + ": want " + brief(ef[i]) + " got " + brief(af[i]));
    if (err["inexact"].get<bool>()) return Mismatch{Verdict::Inexact, ""};
    if (err["text"] != expected["error"]["text"]) return bad("error text differs\n  want: " + brief(expected["error"]["text"]) + "\n  got:  " + brief(err["text"]));
    return Mismatch{};
}

}  // namespace cfgt
