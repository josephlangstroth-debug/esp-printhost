# Known deviations from real Klipper

Behaviour in this tree that differs from real Klipper (or from what a printer needs), which
someone wiring up a printer should know. This is a list of facts, not a to-do list. Last checked
2026-11-26 against branch `stage0-clean`.

## Fans and heaters

- `[controller_fan]` is driven by bed temperature here, not by stepper or heater activity as in
  Klipper. It is built as a `[heater_fan]` whose heater defaults to `heater_bed` (or `extruder` when there is no bed)
  and whose `heater_temp` defaults to 45 C. Klipper's own default is "run while any stepper is
  enabled or any listed heater is on, then idle for `idle_timeout`". The options `idle_timeout`,
  `idle_speed` and `stepper` are read and thrown away, so a config that sets them is accepted but
  does not behave as written.
- `[output_pin]` is digital only. `pwm`, `cycle_time`, `scale`, `hardware_pwm` and
  `maximum_mcu_duration` are accepted and ignored; the pin is a plain on/off output.
- `hardware_pwm` on a fan is also ignored (software PWM is used).

## Security

- There is no authentication on any web endpoint: the G-code console (`/gcode`), the printer.cfg
  editor (`/config`), the settings page, firmware update (`/update`) and file upload are open to
  anyone who can reach the ESP32. The slicer upload API ignores the API key that OrcaSlicer or
  PrusaSlicer asks for. The Moonraker websocket needs no token either.
- The access point is always on and its default password is the upstream one (`skipperflipper`,
  `CONFIG_SKIPPER_AP_PASSWORD`). Anyone who knows it, or can read this repository, can join and
  then control the printer, change its config or flash it.
- The touchscreen dashboard prints the access point password on the screen (tft_screen.c).
- The USB serial/JTAG port accepts G-code lines with no authentication (`usb_gcode_task` in main.c), so
  anyone with a cable has the same control.

## Build and hardware

- The build is configured for 8 MB flash (`tiers/skipper.defaults`, `CONFIG_ESPTOOLPY_FLASHSIZE_8MB`)
  on a chip that has 16 MB. The other 8 MB are unused. The base `sdkconfig.defaults` says 2 MB; the tier file overrides it.
- The motion engine has never printed a part. It has only been run against an RP2040 board
  (BTT SKR Pico); the SKR 2 (STM32F429) is untested, including its dictionary and pin names.
- Images built on the cluster are compile-tested only here (nothing was flashed or booted for this
  cleanup). They contain no Wi-Fi credentials; set them on the /settings page.

## Moonraker and slicer API shim

- Only a small part of the Moonraker API exists (server.info, printer.info, an object list and
  subscription, file upload, a few gcode calls). It is not Moonraker: there is no database, no
  update manager, no authorisation, no webcam or power components. Mainsail is not expected to work with it yet.
- `/server/info` and `/printer/info` now report the real link state (ready only when the board is
  identified and configured). The version strings are neutral shim names, not Klipper or Moonraker versions.
- `/api/version` identifies as "OctoPrint 1.9.0" because PrusaSlicer insists on that prefix.

## G-code and config

- The config reader has no `[include]`, no Jinja templates in `[gcode_macro]` (a macro that contains
  `{` is refused), no macro parameters or variables, and no `rename_existing`. A real RatOS config
  cannot be loaded yet. Sections it does not consume are accepted with a "not used yet" note, including `[ratos]` and `[safe_z_home]`
  (a real `[safe_z_home]` is therefore not applied: use `[homing_override]` for now).
- `START_PRINT`, `END_PRINT`, `PRIME_LINE`, `MAYBE_HOME`, `LOAD_FILAMENT`, `UNLOAD_FILAMENT`, `CENTER`,
  `PARK` and `M600` are unknown commands unless printer.cfg defines a `[gcode_macro]` of that name.
  The panel buttons use `SF_LOAD_FILAMENT` and `SF_UNLOAD_FILAMENT`.
- `QUERY_PROBE` and `SET_PIN` exist and work as in Klipper's basic form; `SET_PIN` accepts only 0 or 1.
- The ATC Semitec 104NT-4-R025H42G thermistor is built in from Klipper's table, but no
  RatOS or V-Minion heater tuning (PID values, fan pins, TMC currents) ships with this tree.
- The on-chip "ESP32-S3 Klipper MCU" link mode (settings: link mode 2) is an experiment that starts from `default_printer_cfg_esp32s3()`; it is not a printer.
