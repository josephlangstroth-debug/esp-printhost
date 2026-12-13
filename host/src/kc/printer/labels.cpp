// SPDX-License-Identifier: GPL-3.0-only
// all_labels() (contract 4.4): the five per-track arrays concatenated, sorted bytewise, unique. Frozen at the base merge. The first include is
// labels.h on purpose: a missing include in that header shows up in this file.
#include <ph/kc/labels.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/labels_io.h>
#include <ph/kc/labels_mcu.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/labels_motion.h>
#include <algorithm>
#include <iterator>

namespace ph::kc {

std::vector<std::string> all_labels() {
    std::vector<std::string> out;
    out.insert(out.end(), lbl::kLabelsCore, lbl::kLabelsCore + std::size(lbl::kLabelsCore));
    out.insert(out.end(), lbl::kLabelsMcu, lbl::kLabelsMcu + std::size(lbl::kLabelsMcu));
    out.insert(out.end(), lbl::kLabelsMotion, lbl::kLabelsMotion + std::size(lbl::kLabelsMotion));
    out.insert(out.end(), lbl::kLabelsIo, lbl::kLabelsIo + std::size(lbl::kLabelsIo));
    out.insert(out.end(), lbl::kLabelsMisc, lbl::kLabelsMisc + std::size(lbl::kLabelsMisc));
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

}  // namespace ph::kc
