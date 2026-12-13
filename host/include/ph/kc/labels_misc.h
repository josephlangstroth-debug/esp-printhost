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
// virtual_sdcard, print_stats and pause_resume (K/extras/virtual_sdcard.py:17-48, print_stats.py:8-17, pause_resume.py:8-32)
inline constexpr const char* VirtualSDInit = "VirtualSD.__init__";
inline constexpr const char* VirtualSDHandleShutdown = "VirtualSD.handle_shutdown";
inline constexpr const char* VirtualSDCmdM20 = "VirtualSD.cmd_M20";
inline constexpr const char* VirtualSDCmdM21 = "VirtualSD.cmd_M21";
inline constexpr const char* VirtualSDCmdM23 = "VirtualSD.cmd_M23";
inline constexpr const char* VirtualSDCmdM24 = "VirtualSD.cmd_M24";
inline constexpr const char* VirtualSDCmdM25 = "VirtualSD.cmd_M25";
inline constexpr const char* VirtualSDCmdM26 = "VirtualSD.cmd_M26";
inline constexpr const char* VirtualSDCmdM27 = "VirtualSD.cmd_M27";
inline constexpr const char* VirtualSDCmdError = "VirtualSD.cmd_error";
inline constexpr const char* VirtualSDCmdSDCARDRESETFILE = "VirtualSD.cmd_SDCARD_RESET_FILE";
inline constexpr const char* VirtualSDCmdSDCARDPRINTFILE = "VirtualSD.cmd_SDCARD_PRINT_FILE";
inline constexpr const char* PrintStatsInit = "PrintStats.__init__";
inline constexpr const char* PrintStatsCmdSETPRINTSTATSINFO = "PrintStats.cmd_SET_PRINT_STATS_INFO";
inline constexpr const char* PauseResumeHandleConnect = "PauseResume.handle_connect";
inline constexpr const char* PauseResumeCmdPAUSE = "PauseResume.cmd_PAUSE";
inline constexpr const char* PauseResumeCmdRESUME = "PauseResume.cmd_RESUME";
inline constexpr const char* PauseResumeCmdCLEARPAUSE = "PauseResume.cmd_CLEAR_PAUSE";
inline constexpr const char* PauseResumeCmdCANCELPRINT = "PauseResume.cmd_CANCEL_PRINT";
inline constexpr const char* PauseResumeHandleCancelRequest = "PauseResume._handle_cancel_request";
inline constexpr const char* PauseResumeHandlePauseRequest = "PauseResume._handle_pause_request";
inline constexpr const char* PauseResumeHandleResumeRequest = "PauseResume._handle_resume_request";
// display_status, respond and tuning_tower (K/extras/display_status.py:10-24, respond.py:15-28, tuning_tower.py:10-23)
inline constexpr const char* DisplayStatusCmdM73 = "DisplayStatus.cmd_M73";
inline constexpr const char* DisplayStatusCmdM117 = "DisplayStatus.cmd_M117";
inline constexpr const char* DisplayStatusCmdSETDISPLAYTEXT = "DisplayStatus.cmd_SET_DISPLAY_TEXT";
inline constexpr const char* HostResponderCmdM118 = "HostResponder.cmd_M118";
inline constexpr const char* HostResponderCmdRESPOND = "HostResponder.cmd_RESPOND";
inline constexpr const char* TuningTowerInit = "TuningTower.__init__";
inline constexpr const char* TuningTowerCmdTUNINGTOWER = "TuningTower.cmd_TUNING_TOWER";
// ratos_homing and fastconfig (R/ratos_homing.py:13-24, R/fastconfig.py:22-35)
inline constexpr const char* RatOSHomingInit = "RatOSHoming.__init__";
inline constexpr const char* RatOSHomingCmdG28 = "RatOSHoming.cmd_G28";
inline constexpr const char* ImmutablePrinterConfigStatusWrapperHandleConnect = "ImmutablePrinterConfigStatusWrapper._handle_connect";
// named_offsets (R/named_offsets.py:79-140)
inline constexpr const char* NamedOffsetManagerHandleConnect = "NamedOffsetManager._handle_connect";
inline constexpr const char* NamedOffsetManagerHandleMotorOff = "NamedOffsetManager._handle_motor_off";
inline constexpr const char* NamedOffsetManagerCmdGETNAMEDOFFSETS = "NamedOffsetManager.cmd_GET_NAMED_OFFSETS";
inline constexpr const char* NamedOffsetManagerCmdSETNAMEDOFFSET = "NamedOffsetManager.cmd_SET_NAMED_OFFSET";
inline constexpr const char* NamedOffsetManagerCmdRESETNAMEDOFFSET = "NamedOffsetManager.cmd_RESET_NAMED_OFFSET";
inline constexpr const char* NamedOffsetManagerCmdSAVEGCODESTATE = "NamedOffsetManager.cmd_SAVE_GCODE_STATE";
inline constexpr const char* NamedOffsetManagerCmdRESTOREGCODESTATE = "NamedOffsetManager.cmd_RESTORE_GCODE_STATE";
inline constexpr const char* NamedOffsetManagerCmdGETPOSITION = "NamedOffsetManager.cmd_GET_POSITION";
// ratos (R/ratos.py:156-178, 226-244): the connect and shutdown handlers and the 18 commands (method name = command name without a leading underscore)
inline constexpr const char* RatOSConnect = "RatOS._connect";
inline constexpr const char* RatOSHandleShutdown = "RatOS._handle_shutdown";
inline constexpr const char* RatOSCmdHELLORATOS = "RatOS.cmd_HELLO_RATOS";
inline constexpr const char* RatOSCmdCACHEISGRAPHFILES = "RatOS.cmd_CACHE_IS_GRAPH_FILES";
inline constexpr const char* RatOSCmdSHOWISGRAPHFILES = "RatOS.cmd_SHOW_IS_GRAPH_FILES";
inline constexpr const char* RatOSCmdCONSOLEECHO = "RatOS.cmd_CONSOLE_ECHO";
inline constexpr const char* RatOSCmdRATOSLOG = "RatOS.cmd_" "RATOS" "_LOG";
inline constexpr const char* RatOSCmdPROCESSGCODEFILE = "RatOS.cmd_PROCESS_GCODE_FILE";
inline constexpr const char* RatOSCmdALLOWUNKNOWNGCODEGENERATOR = "RatOS.cmd_ALLOW_UNKNOWN_GCODE_GENERATOR";
inline constexpr const char* RatOSCmdBYPASSGCODEPROCESSING = "RatOS.cmd_BYPASS_GCODE_PROCESSING";
inline constexpr const char* RatOSCmdSYNCGCODEPOSITION = "RatOS.cmd_SYNC_GCODE_POSITION";
inline constexpr const char* RatOSCmdCHECKBEDMESHPROFILEEXISTS = "RatOS.cmd_CHECK_BED_MESH_PROFILE_EXISTS";
inline constexpr const char* RatOSCmdRAISEERROR = "RatOS.cmd_RAISE_ERROR";
inline constexpr const char* RatOSCmdTRY = "RatOS.cmd_TRY";
inline constexpr const char* RatOSCmdDEBUGECHOSTACKTRACE = "RatOS.cmd_DEBUG_ECHO_STACK_TRACE";
inline constexpr const char* RatOSCmdMOVETOSAFEZHOME = "RatOS.cmd_MOVE_TO_SAFE_Z_HOME";
inline constexpr const char* RatOSCmdBEACONCHECKDIRECTIONALREPEATABILITY = "RatOS.cmd_BEACON_CHECK_DIRECTIONAL_REPEATABILITY";
inline constexpr const char* RatOSCmdCAMERASNAPSHOT = "RatOS.cmd_CAMERA_SNAPSHOT";
inline constexpr const char* RatOSCmdBEACONPROBECLEAN = "RatOS.cmd_BEACON_PROBE_CLEAN";
inline constexpr const char* RatOSCmdSETZEROREFERENCEPOSITION = "RatOS.cmd_SET_ZERO_REFERENCE_POSITION";
// save_variables (K/extras/save_variables.py:10-22, 36)
inline constexpr const char* SaveVariablesCmdSAVEVARIABLE = "SaveVariables.cmd_SAVE_VARIABLE";
inline constexpr const char* const kLabelsMisc[] = { GCodeMacroCmd, GCodeMacroInit, GCodeMacroHandleConnect,
                                                     DelayedGcodeInit, DelayedGcodeHandleReady, DelayedGcodeGcodeTimerEvent, PrinterMCUErrorHandleNotifyMcuShutdown, PrinterMCUErrorHandleNotifyMcuError,
                                                     PrinterSysStatsDisconnect, PrinterStatsGenerateStats, PrinterStatsHandleReady,
                                                     ResonanceGeneratorCmdOSCILLATE, ResonanceGeneratorCmdGENERATERESONANCES, ScrewsTiltAdjustCmdSCREWSTILTCALCULATE,
                                                     VirtualSDInit, VirtualSDHandleShutdown, VirtualSDCmdM20, VirtualSDCmdM21, VirtualSDCmdM23, VirtualSDCmdM24, VirtualSDCmdM25, VirtualSDCmdM26, VirtualSDCmdM27,
                                                     VirtualSDCmdError, VirtualSDCmdSDCARDRESETFILE, VirtualSDCmdSDCARDPRINTFILE, PrintStatsInit, PrintStatsCmdSETPRINTSTATSINFO,
                                                     PauseResumeHandleConnect, PauseResumeCmdPAUSE, PauseResumeCmdRESUME, PauseResumeCmdCLEARPAUSE, PauseResumeCmdCANCELPRINT,
                                                     PauseResumeHandleCancelRequest, PauseResumeHandlePauseRequest, PauseResumeHandleResumeRequest,
                                                     DisplayStatusCmdM73, DisplayStatusCmdM117, DisplayStatusCmdSETDISPLAYTEXT, HostResponderCmdM118, HostResponderCmdRESPOND,
                                                     TuningTowerInit, TuningTowerCmdTUNINGTOWER,
                                                     RatOSHomingInit, RatOSHomingCmdG28, ImmutablePrinterConfigStatusWrapperHandleConnect,
                                                     NamedOffsetManagerHandleConnect, NamedOffsetManagerHandleMotorOff, NamedOffsetManagerCmdGETNAMEDOFFSETS, NamedOffsetManagerCmdSETNAMEDOFFSET,
                                                     NamedOffsetManagerCmdRESETNAMEDOFFSET, NamedOffsetManagerCmdSAVEGCODESTATE, NamedOffsetManagerCmdRESTOREGCODESTATE, NamedOffsetManagerCmdGETPOSITION,
                                                     RatOSConnect, RatOSHandleShutdown, RatOSCmdHELLORATOS, RatOSCmdCACHEISGRAPHFILES, RatOSCmdSHOWISGRAPHFILES, RatOSCmdCONSOLEECHO,
                                                     RatOSCmdRATOSLOG, RatOSCmdPROCESSGCODEFILE, RatOSCmdALLOWUNKNOWNGCODEGENERATOR, RatOSCmdBYPASSGCODEPROCESSING,
                                                     RatOSCmdSYNCGCODEPOSITION, RatOSCmdCHECKBEDMESHPROFILEEXISTS, RatOSCmdRAISEERROR, RatOSCmdTRY, RatOSCmdDEBUGECHOSTACKTRACE,
                                                     RatOSCmdMOVETOSAFEZHOME, RatOSCmdBEACONCHECKDIRECTIONALREPEATABILITY, RatOSCmdCAMERASNAPSHOT, RatOSCmdBEACONPROBECLEAN,
                                                     RatOSCmdSETZEROREFERENCEPOSITION, SaveVariablesCmdSAVEVARIABLE };
}  // namespace ph::kc::lbl
