// SPDX-License-Identifier: GPL-3.0-only
// The io label array (contract 4.4): the Type.method texts of the callables that the io track registers (identifier rule of contract 4.4; a text
// that Python modules of more than one track produce lives in labels_core.h).
#pragma once
namespace ph::kc::lbl {
inline constexpr const char* PrinterHeatersLoadConfig = "PrinterHeaters.load_config";
inline constexpr const char* PrinterHeatersHandleReady = "PrinterHeaters._handle_ready";
inline constexpr const char* PrinterHeatersTurnOffAllHeaters = "PrinterHeaters.turn_off_all_heaters";
inline constexpr const char* PrinterHeatersCmdTURNOFFHEATERS = "PrinterHeaters.cmd_TURN_OFF_HEATERS";
inline constexpr const char* PrinterHeatersCmdM105 = "PrinterHeaters.cmd_M105";
inline constexpr const char* PrinterHeatersCmdTEMPERATUREWAIT = "PrinterHeaters.cmd_TEMPERATURE_WAIT";
inline constexpr const char* HelperTemperatureDiagnosticsInit = "HelperTemperatureDiagnostics.__init__";
inline constexpr const char* QueryADCCmdQUERYADC = "QueryADC.cmd_QUERY_ADC";
inline constexpr const char* PrinterSensorGenericInit = "PrinterSensorGeneric.__init__";
inline constexpr const char* TemperatureHOSTInit = "Temperature_HOST.__init__";
inline constexpr const char* HeaterCheckHandleConnect = "HeaterCheck.handle_connect";
inline constexpr const char* HeaterCheckHandleShutdown = "HeaterCheck.handle_shutdown";
inline constexpr const char* PIDCalibrateCmdPIDCALIBRATE = "PIDCalibrate.cmd_PID_CALIBRATE";
inline constexpr const char* HeaterInit = "Heater.__init__";
inline constexpr const char* HeaterHandleShutdown = "Heater._handle_shutdown";
inline constexpr const char* PrinterHeaterBedInit = "PrinterHeaterBed.__init__";
inline constexpr const char* PrinterHeaterBedCmdM140 = "PrinterHeaterBed.cmd_M140";
inline constexpr const char* PrinterHeaterBedCmdM190 = "PrinterHeaterBed.cmd_M190";
inline constexpr const char* GCodeRequestQueueHandleConnect = "GCodeRequestQueue._handle_connect";
inline constexpr const char* DisplayTemplateInit = "DisplayTemplate.__init__";
inline constexpr const char* DisplayGroupInit = "DisplayGroup.__init__";
inline constexpr const char* PrinterTemplateEvaluatorInit = "PrinterTemplateEvaluator.__init__";
inline constexpr const char* LookupDisplayTemplates = "lookup_display_templates";
inline constexpr const char* LookupTemplateEval = "lookup_template_eval";
inline constexpr const char* const kLabelsIo[] = { PrinterHeatersLoadConfig, PrinterHeatersHandleReady, PrinterHeatersTurnOffAllHeaters, PrinterHeatersCmdTURNOFFHEATERS,
    PrinterHeatersCmdM105, PrinterHeatersCmdTEMPERATUREWAIT, HelperTemperatureDiagnosticsInit, QueryADCCmdQUERYADC,
    PrinterSensorGenericInit, TemperatureHOSTInit, HeaterCheckHandleConnect, HeaterCheckHandleShutdown, PIDCalibrateCmdPIDCALIBRATE,
    HeaterInit, HeaterHandleShutdown, PrinterHeaterBedInit, PrinterHeaterBedCmdM140, PrinterHeaterBedCmdM190,
    GCodeRequestQueueHandleConnect, DisplayTemplateInit, DisplayGroupInit, PrinterTemplateEvaluatorInit, LookupDisplayTemplates, LookupTemplateEval };
}  // namespace ph::kc::lbl
