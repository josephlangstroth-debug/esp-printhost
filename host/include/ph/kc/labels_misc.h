// SPDX-License-Identifier: GPL-3.0-only
// The misc label array (contract 4.4): the skeleton seeds it with its one real label so that the array is not empty; the misc track adds the rest
// of its texts (identifier rule of contract 4.4; a text that Python modules of more than one track produce lives in labels_core.h).
#pragma once
namespace ph::kc::lbl {
inline constexpr const char* GCodeMacroCmd = "GCodeMacro.cmd";
inline constexpr const char* const kLabelsMisc[] = { GCodeMacroCmd };
}  // namespace ph::kc::lbl
