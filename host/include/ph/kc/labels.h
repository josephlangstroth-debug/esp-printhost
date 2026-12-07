// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <string>
#include <vector>
namespace ph::kc {
std::vector<std::string> all_labels();      // labels.cpp (frozen): the five arrays below concatenated, sorted bytewise, unique;
                                            // a text that two arrays hold is a failure of core_skeleton_links
namespace lbl { /* one constant per label text, defined in labels_<track>.h */ }
}
