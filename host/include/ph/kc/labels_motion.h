// SPDX-License-Identifier: GPL-3.0-only
// The motion label array (contract 4.4): the skeleton seeds it with its one real label so that the array is not empty; the motion track adds the rest
// of its texts (identifier rule of contract 4.4; a text that Python modules of more than one track produce lives in labels_core.h).
#pragma once
namespace ph::kc::lbl {
inline constexpr const char* ToolHeadInit = "ToolHead.__init__";
inline constexpr const char* MCUStepperQueryMcuPosition = "MCU_stepper._query_mcu_position";
inline constexpr const char* const kLabelsMotion[] = { ToolHeadInit, MCUStepperQueryMcuPosition };
}  // namespace ph::kc::lbl
