// SPDX-License-Identifier: GPL-3.0-only
// The core label array (contract 4.4): the two core-only texts and the module-level function names that Python modules of more than one track
// produce. The other tracks include this header for these constants and never define them (two definitions of one text would be a redefinition
// in ph::kc::lbl and two array entries, which core_skeleton_links reports).
#pragma once
namespace ph::kc::lbl {
inline constexpr const char* Anon = "<anon>";
inline constexpr const char* ReactorCallbackInvoke = "ReactorCallback.invoke";
inline constexpr const char* AddPrinterObjects = "add_printer_objects";
inline constexpr const char* AddEarlyPrinterObjects = "add_early_printer_objects";
inline constexpr const char* LoadConfig = "load_config";
inline constexpr const char* LoadConfigPrefix = "load_config_prefix";
inline constexpr const char* PrinterReadConfig = "Printer._read_config";
inline constexpr const char* GCodeDispatchHandleReady = "GCodeDispatch._handle_ready";
inline constexpr const char* GCodeDispatchHandleShutdown = "GCodeDispatch._handle_shutdown";
inline constexpr const char* GCodeDispatchHandleDisconnect = "GCodeDispatch._handle_disconnect";
inline constexpr const char* GCodeDispatchCmdM110 = "GCodeDispatch.cmd_M110";
inline constexpr const char* GCodeDispatchCmdM112 = "GCodeDispatch.cmd_M112";
inline constexpr const char* GCodeDispatchCmdM115 = "GCodeDispatch.cmd_M115";
inline constexpr const char* GCodeDispatchCmdRESTART = "GCodeDispatch.cmd_RESTART";
inline constexpr const char* GCodeDispatchCmdFIRMWARERESTART = "GCodeDispatch.cmd_FIRMWARE_RESTART";
inline constexpr const char* GCodeDispatchCmdECHO = "GCodeDispatch.cmd_ECHO";
inline constexpr const char* GCodeDispatchCmdSTATUS = "GCodeDispatch.cmd_STATUS";
inline constexpr const char* GCodeDispatchCmdHELP = "GCodeDispatch.cmd_HELP";
inline constexpr const char* GCodeIOHandleReady = "GCodeIO._handle_ready";
inline constexpr const char* GCodeIOHandleShutdown = "GCodeIO._handle_shutdown";
inline constexpr const char* ConfigAutoSaveCmdSAVECONFIG = "ConfigAutoSave.cmd_SAVE_CONFIG";
inline constexpr const char* const kLabelsCore[] = { Anon, ReactorCallbackInvoke, AddPrinterObjects, AddEarlyPrinterObjects, LoadConfig, LoadConfigPrefix, PrinterReadConfig,
    GCodeDispatchHandleReady, GCodeDispatchHandleShutdown, GCodeDispatchHandleDisconnect, GCodeDispatchCmdM110, GCodeDispatchCmdM112, GCodeDispatchCmdM115, GCodeDispatchCmdRESTART,
    GCodeDispatchCmdFIRMWARERESTART, GCodeDispatchCmdECHO, GCodeDispatchCmdSTATUS, GCodeDispatchCmdHELP, GCodeIOHandleReady, GCodeIOHandleShutdown, ConfigAutoSaveCmdSAVECONFIG };
}  // namespace ph::kc::lbl
