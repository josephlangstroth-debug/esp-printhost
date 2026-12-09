// SPDX-License-Identifier: GPL-3.0-only
// The motion label array (contract 4.4): the skeleton seeds it with its one real label so that the array is not empty; the motion track adds the rest
// of its texts (identifier rule of contract 4.4; a text that Python modules of more than one track produce lives in labels_core.h).
#pragma once
namespace ph::kc::lbl {
inline constexpr const char* ToolHeadInit = "ToolHead.__init__";
inline constexpr const char* MCUStepperQueryMcuPosition = "MCU_stepper._query_mcu_position";
inline constexpr const char* PrinterStepperEnableHandleRequestRestart = "PrinterStepperEnable._handle_request_restart";
inline constexpr const char* PrinterStepperEnableCmdM18 = "PrinterStepperEnable.cmd_M18";
inline constexpr const char* PrinterStepperEnableCmdSETSTEPPERENABLE = "PrinterStepperEnable.cmd_SET_STEPPER_ENABLE";
inline constexpr const char* ForceMoveCmdSTEPPERBUZZ = "ForceMove.cmd_STEPPER_BUZZ";
inline constexpr const char* ForceMoveCmdFORCEMOVE = "ForceMove.cmd_FORCE_MOVE";
inline constexpr const char* ForceMoveCmdSETKINEMATICPOSITION = "ForceMove.cmd_SET_KINEMATIC_POSITION";
inline constexpr const char* PrinterMotionReportConnect = "PrinterMotionReport._connect";
inline constexpr const char* PrinterMotionReportShutdown = "PrinterMotionReport._shutdown";
inline constexpr const char* QueryEndstopsCmdQUERYENDSTOPS = "QueryEndstops.cmd_QUERY_ENDSTOPS";
inline constexpr const char* PrinterHomingCmdG28 = "PrinterHoming.cmd_G28";
inline constexpr const char* PrinterStepper = "PrinterStepper";
inline constexpr const char* PrinterRailAddExtraStepper = "PrinterRail.add_extra_stepper";
inline constexpr const char* ProbeEndstopWrapperInit = "ProbeEndstopWrapper.__init__";
inline constexpr const char* ProbeCommandHelperCmdQUERYPROBE = "ProbeCommandHelper.cmd_QUERY_PROBE";
inline constexpr const char* ProbeCommandHelperCmdPROBE = "ProbeCommandHelper.cmd_PROBE";
inline constexpr const char* ProbeCommandHelperCmdPROBECALIBRATE = "ProbeCommandHelper.cmd_PROBE_CALIBRATE";
inline constexpr const char* ProbeCommandHelperCmdPROBEACCURACY = "ProbeCommandHelper.cmd_PROBE_ACCURACY";
inline constexpr const char* ProbeCommandHelperCmdZOFFSETAPPLYPROBE = "ProbeCommandHelper.cmd_Z_OFFSET_APPLY_PROBE";
inline constexpr const char* HomingViaProbeHelperHandleMcuIdentify = "HomingViaProbeHelper._handle_mcu_identify";
inline constexpr const char* HomingViaProbeHelperHandleHomingMoveBegin = "HomingViaProbeHelper._handle_homing_move_begin";
inline constexpr const char* HomingViaProbeHelperHandleHomingMoveEnd = "HomingViaProbeHelper._handle_homing_move_end";
inline constexpr const char* HomingViaProbeHelperHandleHomeRailsBegin = "HomingViaProbeHelper._handle_home_rails_begin";
inline constexpr const char* HomingViaProbeHelperHandleHomeRailsEnd = "HomingViaProbeHelper._handle_home_rails_end";
inline constexpr const char* HomingViaProbeHelperHandleCommandError = "HomingViaProbeHelper._handle_command_error";
inline constexpr const char* ProbeSessionHelperHandleCommandError = "ProbeSessionHelper._handle_command_error";
inline constexpr const char* GCodeMoveHandleReady = "GCodeMove._handle_ready";
inline constexpr const char* GCodeMoveHandleShutdown = "GCodeMove._handle_shutdown";
inline constexpr const char* GCodeMoveResetLastPosition = "GCodeMove.reset_last_position";
inline constexpr const char* GCodeMoveHandleActivateExtruder = "GCodeMove._handle_activate_extruder";
inline constexpr const char* GCodeMoveHandleHomeRailsEnd = "GCodeMove._handle_home_rails_end";
inline constexpr const char* GCodeMoveCmdG1 = "GCodeMove.cmd_G1";
inline constexpr const char* GCodeMoveCmdG20 = "GCodeMove.cmd_G20";
inline constexpr const char* GCodeMoveCmdG21 = "GCodeMove.cmd_G21";
inline constexpr const char* GCodeMoveCmdM82 = "GCodeMove.cmd_M82";
inline constexpr const char* GCodeMoveCmdM83 = "GCodeMove.cmd_M83";
inline constexpr const char* GCodeMoveCmdG90 = "GCodeMove.cmd_G90";
inline constexpr const char* GCodeMoveCmdG91 = "GCodeMove.cmd_G91";
inline constexpr const char* GCodeMoveCmdG92 = "GCodeMove.cmd_G92";
inline constexpr const char* GCodeMoveCmdM220 = "GCodeMove.cmd_M220";
inline constexpr const char* GCodeMoveCmdM221 = "GCodeMove.cmd_M221";
inline constexpr const char* GCodeMoveCmdSETGCODEOFFSET = "GCodeMove.cmd_SET_GCODE_OFFSET";
inline constexpr const char* GCodeMoveCmdSAVEGCODESTATE = "GCodeMove.cmd_SAVE_GCODE_STATE";
inline constexpr const char* GCodeMoveCmdRESTOREGCODESTATE = "GCodeMove.cmd_RESTORE_GCODE_STATE";
inline constexpr const char* GCodeMoveCmdM114 = "GCodeMove.cmd_M114";
inline constexpr const char* GCodeMoveCmdGETPOSITION = "GCodeMove.cmd_GET_POSITION";
inline constexpr const char* ManualProbeInit = "ManualProbe.__init__";
inline constexpr const char* ManualProbeCmdMANUALPROBE = "ManualProbe.cmd_MANUAL_PROBE";
inline constexpr const char* ManualProbeCmdZENDSTOPCALIBRATE = "ManualProbe.cmd_Z_ENDSTOP_CALIBRATE";
inline constexpr const char* ManualProbeCmdZOFFSETAPPLYENDSTOP = "ManualProbe.cmd_Z_OFFSET_APPLY_ENDSTOP";
inline constexpr const char* ManualProbeCmdZOFFSETAPPLYDELTAENDSTOPS = "ManualProbe.cmd_Z_OFFSET_APPLY_DELTA_ENDSTOPS";
inline constexpr const char* IdleTimeoutInit = "IdleTimeout.__init__";
inline constexpr const char* IdleTimeoutHandleReady = "IdleTimeout.handle_ready";
inline constexpr const char* IdleTimeoutCmdSETIDLETIMEOUT = "IdleTimeout.cmd_SET_IDLE_TIMEOUT";
inline constexpr const char* IdleTimeoutTimeoutHandler = "IdleTimeout.timeout_handler";
inline constexpr const char* IdleTimeoutHandleSyncPrintTime = "IdleTimeout.handle_sync_print_time";
inline constexpr const char* ToolHeadFlushHandler = "ToolHead._flush_handler";
inline constexpr const char* ToolHeadPrimingHandler = "ToolHead._priming_handler";   // plan 3 (contract 4.16): toolhead.py:399-400, a runtime registration
inline constexpr const char* ToolHeadCmdG4 = "ToolHead.cmd_G4";
inline constexpr const char* ToolHeadCmdM400 = "ToolHead.cmd_M400";
inline constexpr const char* ToolHeadCmdSETVELOCITYLIMIT = "ToolHead.cmd_SET_VELOCITY_LIMIT";
inline constexpr const char* ToolHeadCmdM204 = "ToolHead.cmd_M204";
inline constexpr const char* ToolHeadHandleShutdown = "ToolHead._handle_shutdown";
inline constexpr const char* CartKinematicsMotorOff = "CartKinematics._motor_off";
inline constexpr const char* PrinterExtruderInit = "PrinterExtruder.__init__";
inline constexpr const char* ExtruderStepperHandleConnect = "ExtruderStepper._handle_connect";
inline constexpr const char* PrinterExtruderCmdM104 = "PrinterExtruder.cmd_M104";
inline constexpr const char* PrinterExtruderCmdM109 = "PrinterExtruder.cmd_M109";
inline constexpr const char* InputShaperConnect = "InputShaper.connect";
inline constexpr const char* InputShaperCmdSETINPUTSHAPER = "InputShaper.cmd_SET_INPUT_SHAPER";
inline constexpr const char* FirmwareRetractionCmdSETRETRACTION = "FirmwareRetraction.cmd_SET_RETRACTION";
inline constexpr const char* FirmwareRetractionCmdGETRETRACTION = "FirmwareRetraction.cmd_GET_RETRACTION";
inline constexpr const char* FirmwareRetractionCmdG10 = "FirmwareRetraction.cmd_G10";
inline constexpr const char* FirmwareRetractionCmdG11 = "FirmwareRetraction.cmd_G11";
inline constexpr const char* PrinterSkewHandleConnect = "PrinterSkew._handle_connect";
inline constexpr const char* PrinterSkewCmdGETCURRENTSKEW = "PrinterSkew.cmd_GET_CURRENT_SKEW";
inline constexpr const char* PrinterSkewCmdCALCMEASUREDSKEW = "PrinterSkew.cmd_CALC_MEASURED_SKEW";
inline constexpr const char* PrinterSkewCmdSETSKEW = "PrinterSkew.cmd_SET_SKEW";
inline constexpr const char* PrinterSkewCmdSKEWPROFILE = "PrinterSkew.cmd_SKEW_PROFILE";
inline constexpr const char* ExcludeObjectInit = "ExcludeObject.__init__";
inline constexpr const char* ExcludeObjectHandleConnect = "ExcludeObject._handle_connect";
inline constexpr const char* ExcludeObjectResetFile = "ExcludeObject._reset_file";
inline constexpr const char* ExcludeObjectCmdEXCLUDEOBJECTSTART = "ExcludeObject.cmd_EXCLUDE_OBJECT_START";
inline constexpr const char* ExcludeObjectCmdEXCLUDEOBJECTEND = "ExcludeObject.cmd_EXCLUDE_OBJECT_END";
inline constexpr const char* ExcludeObjectCmdEXCLUDEOBJECT = "ExcludeObject.cmd_EXCLUDE_OBJECT";
inline constexpr const char* ExcludeObjectCmdEXCLUDEOBJECTDEFINE = "ExcludeObject.cmd_EXCLUDE_OBJECT_DEFINE";
inline constexpr const char* BedMeshInit = "BedMesh.__init__";
inline constexpr const char* BedMeshHandleConnect = "BedMesh.handle_connect";
inline constexpr const char* BedMeshCalibrateCmdBEDMESHCALIBRATE = "BedMeshCalibrate.cmd_BED_MESH_CALIBRATE";
inline constexpr const char* ProfileManagerCmdBEDMESHPROFILE = "ProfileManager.cmd_BED_MESH_PROFILE";
inline constexpr const char* BedMeshCmdBEDMESHOUTPUT = "BedMesh.cmd_BED_MESH_OUTPUT";
inline constexpr const char* BedMeshCmdBEDMESHMAP = "BedMesh.cmd_BED_MESH_MAP";
inline constexpr const char* BedMeshCmdBEDMESHCLEAR = "BedMesh.cmd_BED_MESH_CLEAR";
inline constexpr const char* BedMeshCmdBEDMESHOFFSET = "BedMesh.cmd_BED_MESH_OFFSET";
inline constexpr const char* const kLabelsMotion[] = { ToolHeadInit, MCUStepperQueryMcuPosition, PrinterStepperEnableHandleRequestRestart, PrinterStepperEnableCmdM18,
    PrinterStepperEnableCmdSETSTEPPERENABLE, ForceMoveCmdSTEPPERBUZZ, ForceMoveCmdFORCEMOVE, ForceMoveCmdSETKINEMATICPOSITION, PrinterMotionReportConnect,
    PrinterMotionReportShutdown, QueryEndstopsCmdQUERYENDSTOPS, PrinterHomingCmdG28, PrinterStepper, PrinterRailAddExtraStepper, ProbeEndstopWrapperInit,
    ProbeCommandHelperCmdQUERYPROBE, ProbeCommandHelperCmdPROBE, ProbeCommandHelperCmdPROBECALIBRATE, ProbeCommandHelperCmdPROBEACCURACY,
    ProbeCommandHelperCmdZOFFSETAPPLYPROBE, HomingViaProbeHelperHandleMcuIdentify, HomingViaProbeHelperHandleHomingMoveBegin, HomingViaProbeHelperHandleHomingMoveEnd,
    HomingViaProbeHelperHandleHomeRailsBegin, HomingViaProbeHelperHandleHomeRailsEnd, HomingViaProbeHelperHandleCommandError, ProbeSessionHelperHandleCommandError,
    GCodeMoveHandleReady, GCodeMoveHandleShutdown, GCodeMoveResetLastPosition, GCodeMoveHandleActivateExtruder, GCodeMoveHandleHomeRailsEnd, GCodeMoveCmdG1,
    GCodeMoveCmdG20, GCodeMoveCmdG21, GCodeMoveCmdM82, GCodeMoveCmdM83, GCodeMoveCmdG90, GCodeMoveCmdG91, GCodeMoveCmdG92, GCodeMoveCmdM220, GCodeMoveCmdM221,
    GCodeMoveCmdSETGCODEOFFSET, GCodeMoveCmdSAVEGCODESTATE, GCodeMoveCmdRESTOREGCODESTATE, GCodeMoveCmdM114, GCodeMoveCmdGETPOSITION, ManualProbeInit,
    ManualProbeCmdMANUALPROBE, ManualProbeCmdZENDSTOPCALIBRATE, ManualProbeCmdZOFFSETAPPLYENDSTOP, ManualProbeCmdZOFFSETAPPLYDELTAENDSTOPS, IdleTimeoutInit,
    IdleTimeoutHandleReady, IdleTimeoutCmdSETIDLETIMEOUT, IdleTimeoutTimeoutHandler, IdleTimeoutHandleSyncPrintTime, ToolHeadFlushHandler, ToolHeadPrimingHandler, ToolHeadCmdG4,
    ToolHeadCmdM400, ToolHeadCmdSETVELOCITYLIMIT, ToolHeadCmdM204, ToolHeadHandleShutdown, CartKinematicsMotorOff,
    PrinterExtruderInit, ExtruderStepperHandleConnect, PrinterExtruderCmdM104, PrinterExtruderCmdM109,
    InputShaperConnect, InputShaperCmdSETINPUTSHAPER, FirmwareRetractionCmdSETRETRACTION, FirmwareRetractionCmdGETRETRACTION, FirmwareRetractionCmdG10,
    FirmwareRetractionCmdG11, PrinterSkewHandleConnect, PrinterSkewCmdGETCURRENTSKEW, PrinterSkewCmdCALCMEASUREDSKEW, PrinterSkewCmdSETSKEW,
    PrinterSkewCmdSKEWPROFILE, ExcludeObjectInit, ExcludeObjectHandleConnect, ExcludeObjectResetFile, ExcludeObjectCmdEXCLUDEOBJECTSTART,
    ExcludeObjectCmdEXCLUDEOBJECTEND, ExcludeObjectCmdEXCLUDEOBJECT, ExcludeObjectCmdEXCLUDEOBJECTDEFINE, BedMeshInit, BedMeshHandleConnect,
    BedMeshCalibrateCmdBEDMESHCALIBRATE, ProfileManagerCmdBEDMESHPROFILE, BedMeshCmdBEDMESHOUTPUT, BedMeshCmdBEDMESHMAP, BedMeshCmdBEDMESHCLEAR,
    BedMeshCmdBEDMESHOFFSET };
}  // namespace ph::kc::lbl
