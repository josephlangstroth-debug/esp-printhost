// SPDX-License-Identifier: GPL-3.0-only
// Counting replacement of the global operator new/delete (PC measurement tools only). Every block carries a
// 16-byte header that holds its requested size; the counters see requested bytes, not the allocator's own
// overhead. Link tools/alloc_count.cpp into kj_measure and gcode_rt_diff only, never into a test executable.
#pragma once
#include <cstddef>

size_t ac_live();        // bytes currently allocated through operator new
size_t ac_peak();        // high-water mark of ac_live() since start or the last ac_reset_peak()
void ac_reset_peak();    // peak = live now
