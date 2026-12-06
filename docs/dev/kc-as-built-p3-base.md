# Stage 2 kc: as built, plan 2 base track (P3)

Written by Task T0.6 and completed by Task T0.14. The numbers below were printed by the cluster jobs named beside them.

## Re-key

Steps 1 to 10 of T0.6 (the controller committed `refs.sha256` and `acceptance.json` in step 8; the full G0 verdict and the NAS tar of steps 9 and 10 are recorded below).

- Tree: `T05` = `9a8e029fa64eacda07b0f8d7171093a4da4c5370`, `GEN` = `9a8e029fa64eacda07b0f8d7171093a4da4c5370`.
- Step 1 (`G0 --only 3 --force`): `PREV` = `run1.prev.20261206`; run 1 `kc_ref_all: 32 ok, 0 failed, 395 s`, run 2 `32 ok, 0 failed, 392 s`, run 3 `32 ok, 0 failed, 381 s`; 32 lines `3 runs identical [ok]`; `32 tapes in host/test/kc/tape`.
- Step 2 (`rekey-check`, job `s2-p3-base-g0-rekey`): 28 lines `kc_cmp rekey <id> [ok]`, last line `kc_cmp: rekey PASS ids=28`.
- Step 3 (job `s2-p3-base-g0-c0`), every value as printed:

| id | m | crc | cfg | obj | e | config_end rows | k |
|---|---|---|---|---|---|---|---|
| c00 | 45 | 942140474 | 904 | 278 | 1107 | 1 | 1 |
| c01 | 45 | 1076353796 | 905 | 278 | 1107 | 1 | 1 |
| c02 | 45 | 926057313 | 904 | 278 | 1107 | 1 | 1 |
| c03 | 43 | 4221516369 | 904 | 278 | 1107 | 1 | 1 |
| c04 | 46 | 1808537236 | 908 | 279 | 1110 | 1 | 1 |
| m01 | 38 | 3215279577 | 98 | 45 | 215 | 1 | 1 |

  The pinned lines: `c01 step 1`, `c02 pwm 1`, `c03 pwm 1`, `c04 oids 1`, all as expected.

- Step 5 (`G0 --only 4`, then job `s2-p3-base-g0-accdiff`): `real host/test/kc/acceptance.json written from this run (first run) [ok]`; 32 lines `acceptance <id> accepted|excluded [ok]` (31 accepted; `w1_cost2` excluded, as in the committed 28); `c01` to `c04` all `accepted`; `real w1 accepted [ok]`; `real w1 vs R4 t4.serial class-equal [ok]`; `acceptance28 equal` and `4`.
- Step 6 (job `s2-p3-base-g0-manifest`): `unkeyed 119` (64 `settings.jsonl` and `objects.jsonl`, 32 keys for `c01` to `c04` (their other files, tapes and scenarios), 21 `.gcode`, 2 harness tests); `manifest: added 119 keys`, `manifest: updated (73 keys changed, 0 unchecked)`, `manifest: ok (450 keys checked, 0 unchecked)`, `second update identical`. The 73 STALE keys of the first check equal the 73 keys built from the committed `refs.sha256` (28 `e.jsonl`, 28 `m.jsonl`, 8 `m2.jsonl`, 8 keyed harness files, `acceptance.json`): `diff` printed nothing. The working-tree `refs.sha256` holds 450 keys and its five header lines, with `# generator:` set to `GEN`; against HEAD it removes 73 keys and adds 192 lines (73 changed plus 119 added).
- Step 9 (`G0 --track p0`, all ten stages, run on the committed tree `fe58616854f8f10018a2333e0365953a6c56a2a4` with the 32 references of run 1 kept and runs 2 and 3 regenerated): no line holds `[FAIL`; ten stages each with `[ok]` lines; stage 1 `inputs manifest: ok (450 keys checked, 0 unchecked) [ok]` and `inputs kc_scn list: 32 scenario ids [ok]`; stage 3 `virtual run 1: the 32 references of ... are kept` with run 2 `kc_ref_all: 32 ok, 0 failed, 215 s` and run 3 `32 ok, 0 failed, 205 s`, 32 lines `3 runs identical [ok]`, `virtual 32 tapes in host/test/kc/tape [ok]`; stage 8 `manifest update byte-identical [ok]`; last line `GATE G0: PASS`.
- Step 10 (NAS tar): `kc-g0-run1-20261206.tar.gz` in the NAS stage 2 backup directory, 169536349 bytes, checksum file `kc-g0-run1-20261206.tar.gz.sha256` (`sha256sum -c` prints `OK`); the tar lists 32 entries ending `/settings.jsonl`, and its 312 file names and byte sizes equal a `find -printf` of the cluster `run1`. The old tar `kc-g0-run1-20261203.tar.gz` (162434081 bytes) and the cluster directory `run1.prev.20261206` are kept.

## Label inventory

Printed by `kc_cmp.py labels --cut config` over the 32 references of `run1` (job `s2-p3-base-g0-labels`): one `label <text>` line per label in printed order, then the count. T0.10a seeds `kLabelsCore` from this block.

```
label <anon>
label BedMesh.__init__
label BedMesh.cmd_BED_MESH_CLEAR
label BedMesh.cmd_BED_MESH_MAP
label BedMesh.cmd_BED_MESH_OFFSET
label BedMesh.cmd_BED_MESH_OUTPUT
label BedMesh.handle_connect
label BedMeshCalibrate.cmd_BED_MESH_CALIBRATE
label CartKinematics._motor_off
label ClockSync._get_clock_event
label ConfigAutoSave.cmd_SAVE_CONFIG
label ControllerFan.__init__
label ControllerFan.callback
label ControllerFan.handle_connect
label ControllerFan.handle_ready
label DelayedGcode.__init__
label DelayedGcode._gcode_timer_event
label DelayedGcode._handle_ready
label DisplayGroup.__init__
label DisplayStatus.cmd_M117
label DisplayStatus.cmd_M73
label DisplayStatus.cmd_SET_DISPLAY_TEXT
label DisplayTemplate.__init__
label ExcludeObject.__init__
label ExcludeObject._handle_connect
label ExcludeObject._reset_file
label ExcludeObject.cmd_EXCLUDE_OBJECT
label ExcludeObject.cmd_EXCLUDE_OBJECT_DEFINE
label ExcludeObject.cmd_EXCLUDE_OBJECT_END
label ExcludeObject.cmd_EXCLUDE_OBJECT_START
label ExtruderStepper._handle_connect
label Fan._handle_request_restart
label FirmwareRetraction.cmd_G10
label FirmwareRetraction.cmd_G11
label FirmwareRetraction.cmd_GET_RETRACTION
label FirmwareRetraction.cmd_SET_RETRACTION
label ForceMove.cmd_FORCE_MOVE
label ForceMove.cmd_SET_KINEMATIC_POSITION
label ForceMove.cmd_STEPPER_BUZZ
label GCodeDispatch._handle_disconnect
label GCodeDispatch._handle_ready
label GCodeDispatch._handle_shutdown
label GCodeDispatch.cmd_ECHO
label GCodeDispatch.cmd_FIRMWARE_RESTART
label GCodeDispatch.cmd_HELP
label GCodeDispatch.cmd_M110
label GCodeDispatch.cmd_M112
label GCodeDispatch.cmd_M115
label GCodeDispatch.cmd_RESTART
label GCodeDispatch.cmd_STATUS
label GCodeIO._handle_ready
label GCodeIO._handle_shutdown
label GCodeMacro.__init__
label GCodeMacro.cmd
label GCodeMacro.handle_connect
label GCodeMove._handle_activate_extruder
label GCodeMove._handle_home_rails_end
label GCodeMove._handle_ready
label GCodeMove._handle_shutdown
label GCodeMove.cmd_G1
label GCodeMove.cmd_G20
label GCodeMove.cmd_G21
label GCodeMove.cmd_G90
label GCodeMove.cmd_G91
label GCodeMove.cmd_G92
label GCodeMove.cmd_GET_POSITION
label GCodeMove.cmd_M114
label GCodeMove.cmd_M220
label GCodeMove.cmd_M221
label GCodeMove.cmd_M82
label GCodeMove.cmd_M83
label GCodeMove.cmd_RESTORE_GCODE_STATE
label GCodeMove.cmd_SAVE_GCODE_STATE
label GCodeMove.cmd_SET_GCODE_OFFSET
label GCodeMove.reset_last_position
label GCodeRequestQueue._handle_connect
label Heater.__init__
label Heater._handle_shutdown
label HeaterCheck.handle_connect
label HeaterCheck.handle_shutdown
label HelperTemperatureDiagnostics.__init__
label HomingViaProbeHelper._handle_command_error
label HomingViaProbeHelper._handle_home_rails_begin
label HomingViaProbeHelper._handle_home_rails_end
label HomingViaProbeHelper._handle_homing_move_begin
label HomingViaProbeHelper._handle_homing_move_end
label HomingViaProbeHelper._handle_mcu_identify
label HostResponder.cmd_M118
label HostResponder.cmd_RESPOND
label IdleTimeout.__init__
label IdleTimeout.cmd_SET_IDLE_TIMEOUT
label IdleTimeout.handle_ready
label IdleTimeout.handle_sync_print_time
label IdleTimeout.timeout_handler
label ImmutablePrinterConfigStatusWrapper._handle_connect
label InputShaper.cmd_SET_INPUT_SHAPER
label InputShaper.connect
label MCU.__init__
label MCU._connect
label MCU._disconnect
label MCU._firmware_restart
label MCU._mcu_identify
label MCU._ready
label MCU._shutdown
label MCU_stepper._query_mcu_position
label MCU_trsync._shutdown
label ManualProbe.__init__
label ManualProbe.cmd_MANUAL_PROBE
label ManualProbe.cmd_Z_ENDSTOP_CALIBRATE
label ManualProbe.cmd_Z_OFFSET_APPLY_ENDSTOP
label NamedOffsetManager._handle_connect
label NamedOffsetManager._handle_motor_off
label NamedOffsetManager.cmd_GET_NAMED_OFFSETS
label NamedOffsetManager.cmd_GET_POSITION
label NamedOffsetManager.cmd_RESET_NAMED_OFFSET
label NamedOffsetManager.cmd_RESTORE_GCODE_STATE
label NamedOffsetManager.cmd_SAVE_GCODE_STATE
label NamedOffsetManager.cmd_SET_NAMED_OFFSET
label PIDCalibrate.cmd_PID_CALIBRATE
label PauseResume.cmd_CANCEL_PRINT
label PauseResume.cmd_CLEAR_PAUSE
label PauseResume.cmd_PAUSE
label PauseResume.cmd_RESUME
label PauseResume.handle_connect
label PrintStats.__init__
label PrintStats.cmd_SET_PRINT_STATS_INFO
label Printer._read_config
label PrinterExtruder.__init__
label PrinterExtruder.cmd_M104
label PrinterExtruder.cmd_M109
label PrinterFan.cmd_M106
label PrinterFan.cmd_M107
label PrinterHeaterBed.__init__
label PrinterHeaterBed.cmd_M140
label PrinterHeaterBed.cmd_M190
label PrinterHeaterFan.__init__
label PrinterHeaterFan.callback
label PrinterHeaterFan.handle_ready
label PrinterHeaters._handle_ready
label PrinterHeaters.cmd_M105
label PrinterHeaters.cmd_TEMPERATURE_WAIT
label PrinterHeaters.cmd_TURN_OFF_HEATERS
label PrinterHeaters.load_config
label PrinterHeaters.turn_off_all_heaters
label PrinterHoming.cmd_G28
label PrinterMCUError._handle_notify_mcu_error
label PrinterMCUError._handle_notify_mcu_shutdown
label PrinterMotionReport._connect
label PrinterMotionReport._shutdown
label PrinterRail.add_extra_stepper
label PrinterSensorGeneric.__init__
label PrinterSkew._handle_connect
label PrinterSkew.cmd_CALC_MEASURED_SKEW
label PrinterSkew.cmd_GET_CURRENT_SKEW
label PrinterSkew.cmd_SET_SKEW
label PrinterSkew.cmd_SKEW_PROFILE
label PrinterStats.generate_stats
label PrinterStats.handle_ready
label PrinterStepper
label PrinterStepperEnable._handle_request_restart
label PrinterStepperEnable.cmd_M18
label PrinterStepperEnable.cmd_SET_STEPPER_ENABLE
label PrinterSysStats._disconnect
label PrinterTemplateEvaluator.__init__
label ProbeCommandHelper.cmd_PROBE
label ProbeCommandHelper.cmd_PROBE_ACCURACY
label ProbeCommandHelper.cmd_PROBE_CALIBRATE
label ProbeCommandHelper.cmd_QUERY_PROBE
label ProbeCommandHelper.cmd_Z_OFFSET_APPLY_PROBE
label ProbeEndstopWrapper.__init__
label ProbeSessionHelper._handle_command_error
label ProfileManager.cmd_BED_MESH_PROFILE
label QueryADC.cmd_QUERY_ADC
label QueryEndstops.cmd_QUERY_ENDSTOPS
label RatOS._connect
label RatOS._handle_shutdown
label RatOS.cmd_ALLOW_UNKNOWN_GCODE_GENERATOR
label RatOS.cmd_BEACON_CHECK_DIRECTIONAL_REPEATABILITY
label RatOS.cmd_BEACON_PROBE_CLEAN
label RatOS.cmd_BYPASS_GCODE_PROCESSING
label RatOS.cmd_CACHE_IS_GRAPH_FILES
label RatOS.cmd_CAMERA_SNAPSHOT
label RatOS.cmd_CHECK_BED_MESH_PROFILE_EXISTS
label RatOS.cmd_CONSOLE_ECHO
label RatOS.cmd_DEBUG_ECHO_STACK_TRACE
label RatOS.cmd_HELLO_RATOS
label RatOS.cmd_MOVE_TO_SAFE_Z_HOME
label RatOS.cmd_PROCESS_GCODE_FILE
label RatOS.cmd_RAISE_ERROR
label RatOS.cmd_RATOS_LOG
label RatOS.cmd_SET_ZERO_REFERENCE_POSITION
label RatOS.cmd_SHOW_IS_GRAPH_FILES
label RatOS.cmd_SYNC_GCODE_POSITION
label RatOS.cmd_TRY
label RatOSHoming.__init__
label RatOSHoming.cmd_G28
label ReactorCallback.invoke
label ResonanceGenerator.cmd_GENERATE_RESONANCES
label ResonanceGenerator.cmd_OSCILLATE
label SaveVariables.cmd_SAVE_VARIABLE
label ScrewsTiltAdjust.cmd_SCREWS_TILT_CALCULATE
label SecondarySync._get_clock_event
label TMCCommandHelper.__init__
label TMCCommandHelper._handle_connect
label TMCCommandHelper._handle_mcu_identify
label TMCCommandHelper._handle_sync_mcu_pos
label Temperature_HOST.__init__
label ToolHead.__init__
label ToolHead._flush_handler
label ToolHead._handle_shutdown
label ToolHead.cmd_G4
label ToolHead.cmd_M204
label ToolHead.cmd_M400
label ToolHead.cmd_SET_VELOCITY_LIMIT
label TuningTower.__init__
label TuningTower.cmd_TUNING_TOWER
label VirtualSD.__init__
label VirtualSD.cmd_M20
label VirtualSD.cmd_M21
label VirtualSD.cmd_M23
label VirtualSD.cmd_M24
label VirtualSD.cmd_M25
label VirtualSD.cmd_M26
label VirtualSD.cmd_M27
label VirtualSD.cmd_SDCARD_PRINT_FILE
label VirtualSD.cmd_SDCARD_RESET_FILE
label VirtualSD.cmd_error
label VirtualSD.handle_shutdown
label add_early_printer_objects
label add_printer_objects
label load_config
label load_config_prefix
label lookup_display_templates
label lookup_template_eval
label lookup_tmc_uart_mutex
labels: 235 distinct
```
