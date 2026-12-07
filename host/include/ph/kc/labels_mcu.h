// SPDX-License-Identifier: GPL-3.0-only
// The mcu label array (contract 4.4): the skeleton seeds it with its one real label so that the array is not empty; the mcu track adds the rest
// of its texts (identifier rule of contract 4.4; a text that Python modules of more than one track produce lives in labels_core.h).
#pragma once
namespace ph::kc::lbl {
inline constexpr const char* MCUMcuIdentify = "MCU._mcu_identify";
inline constexpr const char* ClockSyncGetClockEvent = "ClockSync._get_clock_event";
inline constexpr const char* SecondarySyncGetClockEvent = "SecondarySync._get_clock_event";
inline constexpr const char* const kLabelsMcu[] = { MCUMcuIdentify, ClockSyncGetClockEvent, SecondarySyncGetClockEvent };
}  // namespace ph::kc::lbl
