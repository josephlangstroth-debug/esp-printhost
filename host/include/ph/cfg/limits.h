// SPDX-License-Identifier: GPL-3.0-only
// Resource limits of the configuration loader (design section 13). No limit truncates: exceeding one is an error.
#pragma once
#include <cstddef>

namespace ph::cfg {

struct Limits {
    size_t max_file_bytes = 256 * 1024;
    size_t max_files_read = 256;
    size_t max_include_depth = 16;
    size_t max_glob_matches = 256;
    size_t max_sections = 1024;
    size_t max_options = 8192;
    size_t max_line_bytes = 64 * 1024;
    size_t max_arena_bytes = 1024 * 1024;
};

}  // namespace ph::cfg
