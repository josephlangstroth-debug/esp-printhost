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
inline constexpr const char* const kLabelsMotion[] = { ToolHeadInit, MCUStepperQueryMcuPosition, PrinterStepperEnableHandleRequestRestart, PrinterStepperEnableCmdM18,
    PrinterStepperEnableCmdSETSTEPPERENABLE, ForceMoveCmdSTEPPERBUZZ, ForceMoveCmdFORCEMOVE, ForceMoveCmdSETKINEMATICPOSITION, PrinterMotionReportConnect,
    PrinterMotionReportShutdown, QueryEndstopsCmdQUERYENDSTOPS, PrinterHomingCmdG28, PrinterStepper, PrinterRailAddExtraStepper, ProbeEndstopWrapperInit,
    ProbeCommandHelperCmdQUERYPROBE, ProbeCommandHelperCmdPROBE, ProbeCommandHelperCmdPROBECALIBRATE, ProbeCommandHelperCmdPROBEACCURACY,
    ProbeCommandHelperCmdZOFFSETAPPLYPROBE, HomingViaProbeHelperHandleMcuIdentify, HomingViaProbeHelperHandleHomingMoveBegin, HomingViaProbeHelperHandleHomingMoveEnd,
    HomingViaProbeHelperHandleHomeRailsBegin, HomingViaProbeHelperHandleHomeRailsEnd, HomingViaProbeHelperHandleCommandError, ProbeSessionHelperHandleCommandError };
}  // namespace ph::kc::lbl
