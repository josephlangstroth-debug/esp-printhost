// SPDX-License-Identifier: GPL-3.0-only
// Test kit: the C++ twin of host/tools/ratos_pack.py build_pack, and a PackReader over an image in memory.
#pragma once
#include "ph/cfg/pack.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace cfgt {

// Builds an RPK1 image (layout in ph/cfg/pack.h). Files are sorted by path bytes. A path that is empty, has a leading or trailing '/',
// a NUL, an empty or '.'/'..' component, a duplicate, or names both a file and a directory makes the function throw std::invalid_argument
// naming the path. normalize == true converts CRLF and lone CR to LF and refuses invalid UTF-8 (naming the path), like the Python
// builder; false keeps every byte as given (the reader vectors contain invalid UTF-8 and CR cases the real reader must see unchanged).
std::string pack_build(const std::vector<std::pair<std::string, std::string>>& files, uint32_t seq, const uint8_t tree[20], const uint8_t cfgr[20],
                       bool normalize = true);

// A PackReader over `image`; the string must outlive the reader.
ph::cfg::PackReader mem_reader(const std::string& image);

}  // namespace cfgt
