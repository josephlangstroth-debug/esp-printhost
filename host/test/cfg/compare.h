// SPDX-License-Identifier: GPL-3.0-only
// Comparison of a loader result with an oracle result (plan decisions 3 and 10; design 15.2 classes).
#pragma once
#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace cfgt {

enum class Verdict {
    Exact,        // every named field equal (E0)
    HostRefused,  // Klipper loads the case, the host refuses it with host-only Errors (ph-nonascii-name, ph-limit-*): counted, not failed
    Inexact,      // both fail with the same class and the text carries a non-ASCII repr: compared on the class only (plan decision 3)
    Mismatch,
};

struct Mismatch {
    Verdict verdict = Verdict::Exact;
    std::string what;  // for a Mismatch: the field and the two values
};

// `fields` names the lists compared for an ok=true expectation (any of "files", "sections", "defaults", "raw_config").
// ok=true expected: the actual must have no Klipper-class Error; host-only Errors give HostRefused, else every field is compared.
// ok=false expected: the actual must have a Klipper-class Error with the same class and (unless inexact) the same text, and the
// expected `files` must be a prefix of the actual ones (the host collects after the first error, Klipper stops there).
Mismatch compare_result(const nlohmann::json& expected, const nlohmann::json& actual, const std::vector<std::string>& fields);

}  // namespace cfgt
