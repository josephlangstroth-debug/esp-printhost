// SPDX-License-Identifier: GPL-3.0-only
// The misc label array (contract 4.4): the skeleton seeds it with its one real label so that the array is not empty; the misc track adds the rest
// of its texts (identifier rule of contract 4.4; a text that Python modules of more than one track produce lives in labels_core.h).
#pragma once
namespace ph::kc::lbl {
inline constexpr const char* GCodeMacroCmd = "GCodeMacro.cmd";
// gcode_macro sections (K/extras/gcode_macro.py:127-206)
inline constexpr const char* GCodeMacroInit = "GCodeMacro.__init__";
inline constexpr const char* GCodeMacroHandleConnect = "GCodeMacro.handle_connect";
// delayed_gcode sections (K/extras/delayed_gcode.py:10-41)
inline constexpr const char* DelayedGcodeInit = "DelayedGcode.__init__";
inline constexpr const char* DelayedGcodeHandleReady = "DelayedGcode._handle_ready";
inline constexpr const char* DelayedGcodeGcodeTimerEvent = "DelayedGcode._gcode_timer_event";
// error_mcu (K/extras/error_mcu.py:61-68) and statistics (K/extras/statistics.py:9-74)
inline constexpr const char* PrinterMCUErrorHandleNotifyMcuShutdown = "PrinterMCUError._handle_notify_mcu_shutdown";
inline constexpr const char* PrinterMCUErrorHandleNotifyMcuError = "PrinterMCUError._handle_notify_mcu_error";
inline constexpr const char* PrinterSysStatsDisconnect = "PrinterSysStats._disconnect";
inline constexpr const char* PrinterStatsGenerateStats = "PrinterStats.generate_stats";
inline constexpr const char* PrinterStatsHandleReady = "PrinterStats.handle_ready";
// resonance_generator and screws_tilt_adjust stubs (R/resonance_generator.py:88-94, K/extras/screws_tilt_adjust.py:42-48)
inline constexpr const char* ResonanceGeneratorCmdOSCILLATE = "ResonanceGenerator.cmd_OSCILLATE";
inline constexpr const char* ResonanceGeneratorCmdGENERATERESONANCES = "ResonanceGenerator.cmd_GENERATE_RESONANCES";
inline constexpr const char* ScrewsTiltAdjustCmdSCREWSTILTCALCULATE = "ScrewsTiltAdjust.cmd_SCREWS_TILT_CALCULATE";
inline constexpr const char* const kLabelsMisc[] = { GCodeMacroCmd, GCodeMacroInit, GCodeMacroHandleConnect,
                                                     DelayedGcodeInit, DelayedGcodeHandleReady, DelayedGcodeGcodeTimerEvent, PrinterMCUErrorHandleNotifyMcuShutdown, PrinterMCUErrorHandleNotifyMcuError,
                                                     PrinterSysStatsDisconnect, PrinterStatsGenerateStats, PrinterStatsHandleReady,
                                                     ResonanceGeneratorCmdOSCILLATE, ResonanceGeneratorCmdGENERATERESONANCES, ScrewsTiltAdjustCmdSCREWSTILTCALCULATE };
}  // namespace ph::kc::lbl
