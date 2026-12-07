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
inline constexpr const char* const kLabelsCore[] = { Anon, ReactorCallbackInvoke, AddPrinterObjects, AddEarlyPrinterObjects, LoadConfig, LoadConfigPrefix, PrinterReadConfig };
}  // namespace ph::kc::lbl
