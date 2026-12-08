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
inline constexpr const char* FanHandleRequestRestart = "Fan._handle_request_restart";
inline constexpr const char* PrinterFanCmdM106 = "PrinterFan.cmd_M106";
inline constexpr const char* PrinterFanCmdM107 = "PrinterFan.cmd_M107";
inline constexpr const char* PrinterHeaterFanInit = "PrinterHeaterFan.__init__";
inline constexpr const char* PrinterHeaterFanHandleReady = "PrinterHeaterFan.handle_ready";
inline constexpr const char* PrinterHeaterFanCallback = "PrinterHeaterFan.callback";
inline constexpr const char* ControllerFanInit = "ControllerFan.__init__";
inline constexpr const char* ControllerFanHandleReady = "ControllerFan.handle_ready";
inline constexpr const char* ControllerFanHandleConnect = "ControllerFan.handle_connect";
inline constexpr const char* ControllerFanCallback = "ControllerFan.callback";
inline constexpr const char* TMCCommandHelperInit = "TMCCommandHelper.__init__";
inline constexpr const char* TMCCommandHelperHandleSyncMcuPos = "TMCCommandHelper._handle_sync_mcu_pos";
inline constexpr const char* TMCCommandHelperHandleMcuIdentify = "TMCCommandHelper._handle_mcu_identify";
inline constexpr const char* TMCCommandHelperHandleConnect = "TMCCommandHelper._handle_connect";
inline constexpr const char* LookupTmcUartMutex = "lookup_tmc_uart_mutex";
inline constexpr const char* const kLabelsIo[] = { PrinterHeatersLoadConfig, PrinterHeatersHandleReady, PrinterHeatersTurnOffAllHeaters, PrinterHeatersCmdTURNOFFHEATERS,
    PrinterHeatersCmdM105, PrinterHeatersCmdTEMPERATUREWAIT, HelperTemperatureDiagnosticsInit, QueryADCCmdQUERYADC,
    PrinterSensorGenericInit, TemperatureHOSTInit, HeaterCheckHandleConnect, HeaterCheckHandleShutdown, PIDCalibrateCmdPIDCALIBRATE,
    HeaterInit, HeaterHandleShutdown, PrinterHeaterBedInit, PrinterHeaterBedCmdM140, PrinterHeaterBedCmdM190,
    GCodeRequestQueueHandleConnect, DisplayTemplateInit, DisplayGroupInit, PrinterTemplateEvaluatorInit, LookupDisplayTemplates, LookupTemplateEval,
    FanHandleRequestRestart, PrinterFanCmdM106, PrinterFanCmdM107, PrinterHeaterFanInit, PrinterHeaterFanHandleReady, PrinterHeaterFanCallback,
    ControllerFanInit, ControllerFanHandleReady, ControllerFanHandleConnect, ControllerFanCallback,
    TMCCommandHelperInit, TMCCommandHelperHandleSyncMcuPos, TMCCommandHelperHandleMcuIdentify, TMCCommandHelperHandleConnect, LookupTmcUartMutex };
}  // namespace ph::kc::lbl
