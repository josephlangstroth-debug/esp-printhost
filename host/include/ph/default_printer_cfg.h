// Copyright (C) 2026 Matthew Armstrong (https://github.com/The-Dorkknight)
// SPDX-License-Identifier: GPL-3.0-only. No warranty. Work in progress (0.1.0-wip).
// The printer.cfg the ESP32-S3 starts with (BTT SKR Pico). Shared with the PC tests, which check it
// against the shipped SKR Pico firmware's real data dictionary. Must stay under 4 KB (NVS limit).
#pragma once

namespace ph {

// Pins and PID values from Klipper's config/generic-bigtreetech-skr-pico-v1.0.cfg (v0.13.0).
// sensor_type is Generic 3950 for both: that is what read sensibly on the first hardware test
// (Klipper's sample says EPCOS 100K for the hotend and ATC Semitec 104GT-2 for the bed).
inline const char* default_printer_cfg() {
    return "# printer.cfg for Skipper Flipper (Klipper format), BTT SKR Pico.\n"
           "# Pins from Klipper's SKR Pico sample config. Check sensor_type, run_current and PID values\n"
           "# for YOUR printer. This one has no motors set up: add [stepper_*] sections, or load the\n"
           "# Ender 3 preset as a start. Max 4 KB.\n"
           "# A heater whose thermistor is missing shuts the board down (Klipper's range check):\n"
           "# delete [heater_bed] if no bed thermistor is fitted.\n"
           "[mcu]\nserial: uart\n\n"
           "[printer]\nkinematics: cartesian\nmax_velocity: 300\nmax_accel: 3000\n\n"
           "[extruder]\nstep_pin: gpio14\ndir_pin: !gpio13\nenable_pin: !gpio15\nmicrosteps: 16\n"
           "rotation_distance: 33.500\nheater_pin: gpio23\n# TH0\nsensor_type: Generic 3950\nsensor_pin: gpio27\n"
           "control: pid\npid_Kp: 21.527\npid_Ki: 1.063\npid_Kd: 108.982\nmin_temp: 0\nmax_temp: 250\n\n"
           "[heater_bed]\nheater_pin: gpio21\n# TB\nsensor_type: Generic 3950\nsensor_pin: gpio26\ncontrol: pid\n"
           "pid_Kp: 54.027\npid_Ki: 0.770\npid_Kd: 948.182\nmin_temp: 0\nmax_temp: 130\n\n"
           "[stepper_x]\nstep_pin: gpio11\ndir_pin: !gpio10\nenable_pin: !gpio12\nmicrosteps: 16\n"
           "rotation_distance: 40\nendstop_pin: ^gpio4\nposition_endstop: 0\nposition_max: 235\n\n"
           "[tmc2209 stepper_x]\nuart_pin: gpio9\ntx_pin: gpio8\nuart_address: 0\nrun_current: 0.580\n"
           "stealthchop_threshold: 999999\n\n"
           "[stepper_y]\nstep_pin: gpio6\ndir_pin: !gpio5\nenable_pin: !gpio7\nmicrosteps: 16\n"
           "rotation_distance: 40\nendstop_pin: ^gpio3\nposition_endstop: 0\nposition_max: 235\n\n"
           "[tmc2209 stepper_y]\nuart_pin: gpio9\ntx_pin: gpio8\nuart_address: 2\nrun_current: 0.580\n"
           "stealthchop_threshold: 999999\n\n"
           "[stepper_z]\nstep_pin: gpio19\ndir_pin: gpio28\nenable_pin: !gpio2\nmicrosteps: 16\n"
           "rotation_distance: 8\nendstop_pin: ^gpio25\nposition_endstop: 0.0\nposition_max: 250\n\n"
           "[tmc2209 stepper_z]\nuart_pin: gpio9\ntx_pin: gpio8\nuart_address: 1\nrun_current: 0.580\n"
           "stealthchop_threshold: 999999\n\n"
           "[tmc2209 extruder]\nuart_pin: gpio9\ntx_pin: gpio8\nuart_address: 3\nrun_current: 0.650\n"
           "stealthchop_threshold: 999999\n\n"
           "# FAN0 part cooling (M106/M107); FAN1/FAN2 come on with the hotend above 50 C\n"
           "[fan]\npin: gpio17\n\n"
           "[heater_fan heatbreak_cooling_fan]\npin: gpio18\n\n"
           "[heater_fan controller_fan]\npin: gpio20\n\n"
           "[neopixel board_led]\npin: gpio24\nchain_count: 1\ncolor_order: GRB\ninitial_GREEN: 0.15\n";
}

// WEEDO Tina 2 with a BTT SKR Pico fitted, sensorless homing on every axis. Mechanics (rotation
// distances, homing ends, extruder, PID, speeds) from the community Tina 2 Klipper config
// (github.com/gistogisto/Tina2Klipper, written for the stock board); pins from the SKR Pico preset
// above. Build volume reduced (85 x 105 x 80 instead of 97 x 120 x 91) for a larger custom printhead.
inline const char* default_printer_cfg_tina2() {
    return "# printer.cfg: WEEDO Tina 2 with a BTT SKR Pico + Skipper Flipper. UNTESTED on a Tina 2.\n"
           "# Sensorless homing on X, Y, Z: needs the SKR Pico DIAG jumpers for X, Y, Z fitted.\n"
           "# Before homing, run each motor test: if an axis moves the wrong way, add or remove the\n"
           "# '!' on its dir_pin. driver_SGTHRS: higher = stops more easily (try 60-150).\n"
           "# Z homes UP (to the top, like the stock Tina 2). Then measure: jog down to a sheet of\n"
           "# paper and set position_endstop = 80 - the Z shown. Limits are reduced for a bigger head.\n"
           "[mcu]\nserial: uart\n\n"
           "[printer]\nkinematics: cartesian\nmax_velocity: 97\nmax_accel: 1000\nmax_z_velocity: 10\n"
           "max_z_accel: 250\n\n"
           "[stepper_x]\nstep_pin: gpio11\ndir_pin: !gpio10\nenable_pin: !gpio12\nmicrosteps: 16\n"
           "rotation_distance: 32\nendstop_pin: tmc2209_stepper_x:virtual_endstop\nposition_endstop: 85\n"
           "position_min: 5\nposition_max: 85\nhoming_speed: 16\nhoming_retract_dist: 0\n\n"
           "[tmc2209 stepper_x]\nuart_pin: gpio9\ntx_pin: gpio8\nuart_address: 0\nrun_current: 0.500\n"
           "stealthchop_threshold: 999999\ndiag_pin: ^gpio4\ndriver_SGTHRS: 100\n\n"
           "[stepper_y]\nstep_pin: gpio6\ndir_pin: !gpio5\nenable_pin: !gpio7\nmicrosteps: 16\n"
           "rotation_distance: 32\nendstop_pin: tmc2209_stepper_y:virtual_endstop\nposition_endstop: 0\n"
           "position_max: 105\nhoming_speed: 16\nhoming_retract_dist: 0\n\n"
           "[tmc2209 stepper_y]\nuart_pin: gpio9\ntx_pin: gpio8\nuart_address: 2\nrun_current: 0.500\n"
           "stealthchop_threshold: 999999\ndiag_pin: ^gpio3\ndriver_SGTHRS: 100\n\n"
           "[stepper_z]\nstep_pin: gpio19\ndir_pin: gpio28\nenable_pin: !gpio2\nmicrosteps: 16\n"
           "rotation_distance: 8\nendstop_pin: tmc2209_stepper_z:virtual_endstop\nposition_endstop: 80\n"
           "position_min: -2\nposition_max: 80\nhoming_speed: 4\nhoming_retract_dist: 0\n\n"
           "[tmc2209 stepper_z]\nuart_pin: gpio9\ntx_pin: gpio8\nuart_address: 1\nrun_current: 0.500\n"
           "stealthchop_threshold: 999999\ndiag_pin: ^gpio25\ndriver_SGTHRS: 100\n\n"
           "[extruder]\nstep_pin: gpio14\ndir_pin: !gpio13\nenable_pin: !gpio15\nmicrosteps: 16\n"
           "rotation_distance: 33.725\nnozzle_diameter: 0.4\nfilament_diameter: 1.750\nheater_pin: gpio23\n"
           "sensor_type: EPCOS 100K B57560G104F\nsensor_pin: gpio27\ncontrol: pid\npid_Kp: 41.141\n"
           "pid_Ki: 2.716\npid_Kd: 155.822\nmin_temp: 0\nmax_temp: 240\n\n"
           "[tmc2209 extruder]\nuart_pin: gpio9\ntx_pin: gpio8\nuart_address: 3\nrun_current: 0.500\n"
           "stealthchop_threshold: 999999\n\n"
           "# Sensorless probe: the nozzle is pushed onto the bed until the Z motor stalls. Watch it.\n"
           "[probe]\npin: tmc2209_stepper_z:virtual_endstop\nz_offset: 0\nspeed: 2\n\n"
           "# The SKR Pico's three fan outputs. Test bench: run each Fan test to see which port your fans\n"
           "# are on (the board's LED by that port lights), then swap the pins here if needed.\n"
           "# [fan] = part cooling (M106/M107); heater fans run while the hotend is above 50 C.\n"
           "[fan]\npin: gpio17\n\n"
           "[heater_fan hotend_fan]\npin: gpio18\n\n"
           "[heater_fan fan3]\npin: gpio20\n\n"
           "[neopixel board_led]\npin: gpio24\nchain_count: 1\ncolor_order: GRB\ninitial_GREEN: 0.15\n";
}

// Creality Ender 3 with a BTT SKR Pico in place of its board: Klipper's printer-creality-ender3-2018.cfg
// mechanics (235 x 235 x 250, rotation_distance 40 / 40 / 8, extruder 33.683 (fixed 2026-10-24: was 34.406), EPCOS thermistors,
// its PID values, speeds) on the SKR Pico's pins from Klipper's generic-bigtreetech-skr-pico-v1.0.cfg,
// with the Ender 3's own end switches on the SKR Pico's X / Y / Z endstop ports. The preset shipped
// in the ESP32-S3 firmware (2026-10-20, replacing the Tina 2 one, which is now docs/configs/).
inline const char* default_printer_cfg_ender3() {
    return "# printer.cfg: Creality Ender 3 with a BTT SKR Pico + Skipper Flipper. UNTESTED on an Ender 3.\n"
           "# Mechanics from Klipper's printer-creality-ender3-2018.cfg, pins from its SKR Pico sample.\n"
           "# End switches: X, Y, Z ports. Before homing, run each motor test: if an axis moves the wrong\n"
           "# way, add or remove the '!' on its dir_pin. Then PID-tune both heaters. Max 4 KB.\n"
           "[mcu]\nserial: uart\n\n"
           "[printer]\nkinematics: cartesian\nmax_velocity: 300\nmax_accel: 3000\nmax_z_velocity: 5\nmax_z_accel: 100\n\n"
           "[stepper_x]\nstep_pin: gpio11\ndir_pin: !gpio10\nenable_pin: !gpio12\nmicrosteps: 16\n"
           "rotation_distance: 40\nendstop_pin: ^gpio4\nposition_endstop: 0\nposition_max: 235\nhoming_speed: 50\n\n"
           "[tmc2209 stepper_x]\nuart_pin: gpio9\ntx_pin: gpio8\nuart_address: 0\nrun_current: 0.580\n"
           "stealthchop_threshold: 999999\n\n"
           "[stepper_y]\nstep_pin: gpio6\ndir_pin: !gpio5\nenable_pin: !gpio7\nmicrosteps: 16\n"
           "rotation_distance: 40\nendstop_pin: ^gpio3\nposition_endstop: 0\nposition_max: 235\nhoming_speed: 50\n\n"
           "[tmc2209 stepper_y]\nuart_pin: gpio9\ntx_pin: gpio8\nuart_address: 2\nrun_current: 0.580\n"
           "stealthchop_threshold: 999999\n\n"
           "[stepper_z]\nstep_pin: gpio19\ndir_pin: gpio28\nenable_pin: !gpio2\nmicrosteps: 16\n"
           "rotation_distance: 8\nendstop_pin: ^gpio25\nposition_endstop: 0.0\nposition_max: 250\n\n"
           "[tmc2209 stepper_z]\nuart_pin: gpio9\ntx_pin: gpio8\nuart_address: 1\nrun_current: 0.580\n"
           "stealthchop_threshold: 999999\n\n"
           "[extruder]\nstep_pin: gpio14\ndir_pin: !gpio13\nenable_pin: !gpio15\nmicrosteps: 16\n"
           "rotation_distance: 33.683\nmax_extrude_only_distance: 100.0\nnozzle_diameter: 0.400\nfilament_diameter: 1.750\nheater_pin: gpio23\n"
           "sensor_type: EPCOS 100K B57560G104F\nsensor_pin: gpio27\ncontrol: pid\n"
           "pid_Kp: 21.527\npid_Ki: 1.063\npid_Kd: 108.982\nmin_temp: 0\nmax_temp: 250\n\n"
           "[tmc2209 extruder]\nuart_pin: gpio9\ntx_pin: gpio8\nuart_address: 3\nrun_current: 0.650\n"
           "stealthchop_threshold: 999999\n\n"
           "[heater_bed]\nheater_pin: gpio21\nsensor_type: EPCOS 100K B57560G104F\nsensor_pin: gpio26\n"
           "control: pid\npid_Kp: 54.027\npid_Ki: 0.770\npid_Kd: 948.182\nmin_temp: 0\nmax_temp: 130\n\n"
           "# FAN0 part cooling (M106/M107); FAN1 hotend fan, on above 50 C\n"
           "[fan]\npin: gpio17\n\n"
           "[heater_fan hotend_fan]\npin: gpio18\n\n"
           "[neopixel board_led]\npin: gpio24\nchain_count: 1\ncolor_order: GRB\ninitial_GREEN: 0.15\n";
}

// Standalone All-in-One ESP32-S3 Klipper configuration for Freenove FNK0104B / ES3C28P 2.8" Display.
// Avoids USB (gpio19/20), Flash/PSRAM (gpio26..37), ILI9341 TFT (gpio10..13,45,46), and FT6336 Touch (gpio15..18).
inline const char* default_printer_cfg_esp32s3() {
    return "# printer.cfg: Standalone Full Klipper on ESP32-S3 (Host + On-Chip Klipper MCU + 2.8in Touch UI)\n"
           "# Reserved: USB=19/20, Flash/PSRAM=26..37, 2.8in TFT=10..13/45/46, Touch=15..18.\n"
           "# Free GPIOs used below: 1,2,4,5,6,7,8,9,14,21,41,43,44.\n"
           "[mcu]\nserial: internal\n\n"
           "[printer]\nkinematics: cartesian\nmax_velocity: 300\nmax_accel: 3000\nmax_z_velocity: 10\nmax_z_accel: 200\n\n"
           "[stepper_x]\nstep_pin: gpio4\ndir_pin: gpio5\nenable_pin: !gpio6\nmicrosteps: 16\n"
           "rotation_distance: 40\nendstop_pin: ^gpio14\nposition_endstop: 0\nposition_max: 235\nhoming_speed: 50\n\n"
           "[stepper_y]\nstep_pin: gpio7\ndir_pin: gpio8\nenable_pin: !gpio9\nmicrosteps: 16\n"
           "rotation_distance: 40\nendstop_pin: ^gpio21\nposition_endstop: 0\nposition_max: 235\nhoming_speed: 50\n\n"
           "[stepper_z]\nstep_pin: gpio1\ndir_pin: gpio2\nenable_pin: !gpio41\nmicrosteps: 16\n"
           "rotation_distance: 8\nendstop_pin: ^gpio43\nposition_endstop: 0.0\nposition_max: 250\nhoming_speed: 8\n\n"
           "[fan]\npin: gpio44\n\n"
           "[gcode_macro HELLO_KLIPPER]\ngcode:\n  M114\n  QUERY_ENDSTOPS\n";
}

// RatRig V-Minion 1.0 (RatOS Edition) with BIGTREETECH SKR 2 + Bondtech LGX Lite + Rapido/Dragonfly
// (ATC Semitec 104NT-4-R025H42G) + physical X/Y endstop switches + SuperPINDA inductive Z probe.
// Connects to ESP32-S3 over the SKR 2's 5-pin TFT (UART1) header: PA9 (TX1) -> GPIO44, PA10 (RX1) -> GPIO43, GND -> GND.
inline const char* default_printer_cfg_vminion_skr2() {
    return "# RatOS ESP32-S3 Edition - RatRig V-Minion 1.0 (BIGTREETECH SKR 2)\n"
           "# Extruder: Bondtech LGX Lite | Hotend: ATC Semitec 104NT-4-R025H42G | Probe: SuperPINDA (^PE4)\n"
           "# UART wiring: SKR 2 TFT port PA9(TX1)->ESP GPIO44(RX), PA10(RX1)->ESP GPIO43(TX), GND->GND @ 250000.\n"
           "# SAFETY BEFORE FIRST G28: 1) Run QUERY_ENDSTOPS & QUERY_PROBE (metal under SuperPINDA = TRIGGERED).\n"
           "# 2) Check Z leadscrew pitch: rotation_distance is 4 (TR8x4) or 8 (TR8x8).\n"
           "[mcu]\nserial: uart\n\n"
           "# Required on BTT SKR 2: enables high-side power MOSFET for all stepper drivers\n"
           "[output_pin motor_power]\npin: PC13\nvalue: 1\n\n"
           "[printer]\nkinematics: cartesian\nmax_velocity: 300\nmax_accel: 4000\nmax_z_velocity: 15\n"
           "max_z_accel: 200\nsquare_corner_velocity: 5.0\n\n"
           "[stepper_x]\nstep_pin: PE2\ndir_pin: PE1\nenable_pin: !PE3\nmicrosteps: 16\n"
           "rotation_distance: 40\nendstop_pin: ^PC1\nposition_min: 0\nposition_endstop: 0\n"
           "position_max: 180\nhoming_speed: 50\nhoming_retract_dist: 5.0\n\n"
           "[tmc2209 stepper_x]\nuart_pin: PE0\nrun_current: 0.800\nstealthchop_threshold: 0\n\n"
           "[stepper_y]\nstep_pin: PD5\ndir_pin: !PD4\nenable_pin: !PD6\nmicrosteps: 16\n"
           "rotation_distance: 40\nendstop_pin: ^PC3\nposition_min: 0\nposition_endstop: 0\n"
           "position_max: 180\nhoming_speed: 50\nhoming_retract_dist: 5.0\n\n"
           "[tmc2209 stepper_y]\nuart_pin: PD3\nrun_current: 0.800\nstealthchop_threshold: 0\n\n"
           "[stepper_z]\nstep_pin: PA15\ndir_pin: !PA8\nenable_pin: !PD1\nmicrosteps: 16\n"
           "rotation_distance: 4\nendstop_pin: probe:z_virtual_endstop\nposition_min: -5.0\n"
           "position_max: 180\nhoming_speed: 8\nsecond_homing_speed: 3\nhoming_retract_dist: 3.0\n\n"
           "[tmc2209 stepper_z]\nuart_pin: PD0\nrun_current: 0.800\nstealthchop_threshold: 0\n\n"
           "[extruder]\nstep_pin: PD15\ndir_pin: PD14\nenable_pin: !PC7\nmicrosteps: 16\n"
           "rotation_distance: 5.57\nnozzle_diameter: 0.400\nfilament_diameter: 1.750\n"
           "max_extrude_only_distance: 200.0\nmax_extrude_only_velocity: 120.0\nmax_extrude_only_accel: 800.0\n"
           "pressure_advance: 0.040\nheater_pin: PB3\nsensor_type: ATC Semitec 104NT-4-R025H42G\nsensor_pin: PA2\n"
           "control: pid\npid_Kp: 28.450\npid_Ki: 1.950\npid_Kd: 103.840\nmin_temp: 0\nmax_temp: 290\n\n"
           "[tmc2209 extruder]\nuart_pin: PC6\nrun_current: 0.550\nstealthchop_threshold: 0\n\n"
           "[heater_bed]\nheater_pin: PD7\nsensor_type: Generic 3950\nsensor_pin: PA1\ncontrol: pid\n"
           "pid_Kp: 63.210\npid_Ki: 2.450\npid_Kd: 407.700\nmin_temp: 0\nmax_temp: 130\n\n"
           "[probe]\npin: ^PE4\nx_offset: -27.8\ny_offset: -12.0\nz_offset: 0.800\nspeed: 5.0\nlift_speed: 15.0\n\n"
           "[safe_z_home]\nhome_xy_position: 117.8, 102.0\nspeed: 120\nz_hop: 5.0\nz_hop_speed: 15.0\n\n"
           "[bed_mesh]\nspeed: 150\nhorizontal_move_z: 5.0\nmesh_min: 15, 15\nmesh_max: 150, 165\n"
           "probe_count: 5, 5\nalgorithm: bicubic\n\n"
           "# SKR 2 fans: PB6 = FAN1 (part cooling), PB7 = FAN0 (hotend fan), PB5 = FAN2 (controller fan)\n"
           "[fan]\npin: PB6\n\n"
           "[heater_fan toolhead_cooling_fan]\npin: PB7\nheater: extruder\nheater_temp: 50.0\n\n"
           "[controller_fan controller_fan]\npin: PB5\nheater: heater_bed\nheater_temp: 45.0\n\n"
           "[input_shaper]\nshaper_type_x: mzv\nshaper_freq_x: 55.0\nshaper_type_y: mzv\nshaper_freq_y: 42.0\n\n"
           "[gcode_arcs]\nresolution: 0.5\n\n"
           "[exclude_object]\n\n"
           "[ratos]\n";
}

}  // namespace ph
