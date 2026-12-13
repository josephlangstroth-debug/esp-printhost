// SPDX-License-Identifier: GPL-3.0-only
// The mcu label array (contract 4.4): the Type.method texts of the callables that the mcu track registers (identifier rule of contract 4.4; a text
// that Python modules of more than one track produce lives in labels_core.h).
#pragma once
namespace ph::kc::lbl {
inline constexpr const char* MCUInit = "MCU.__init__";
inline constexpr const char* MCUFirmwareRestart = "MCU._firmware_restart";
inline constexpr const char* MCUMcuIdentify = "MCU._mcu_identify";
inline constexpr const char* MCUConnect = "MCU._connect";
inline constexpr const char* MCUShutdown = "MCU._shutdown";
inline constexpr const char* MCUDisconnect = "MCU._disconnect";
inline constexpr const char* MCUReady = "MCU._ready";
inline constexpr const char* MCUFirmwareRestartBridge = "MCU._firmware_restart_bridge";
inline constexpr const char* ClockSyncGetClockEvent = "ClockSync._get_clock_event";
inline constexpr const char* SecondarySyncGetClockEvent = "SecondarySync._get_clock_event";
inline constexpr const char* MCUTrsyncShutdown = "MCU_trsync._shutdown";
inline constexpr const char* const kLabelsMcu[] = { MCUInit, MCUFirmwareRestart, MCUMcuIdentify, MCUConnect, MCUShutdown, MCUDisconnect, MCUReady,
    MCUFirmwareRestartBridge, ClockSyncGetClockEvent, SecondarySyncGetClockEvent, MCUTrsyncShutdown };
}  // namespace ph::kc::lbl
