# Stage 2 kc: as built, plan 2 io track (P3)

Written by Task I.15 on branch `s3-io`, over the tree of commit `78b8900` (I.14), which the branch gate below ran on. The note is committed later (`87f3f7c`), and that commit adds only this file (`git diff --stat 78b8900..87f3f7c` lists `docs/dev/kc-as-built-p3-io.md` alone), so the gate verdict holds for the committed tree. Every number was printed by the cluster jobs named in the sections below. The track delivers contract 6.3 (F2b): `PrinterHeaters` with the default-sensor load, the thermistor numerics and the owner pairs of contract 7, the ADC sensors with `query_adc`, `temperature_sensor`, `temperature_mcu`, the host-sensor stub, `heater_bed` with `Heater` and its two controls, `verify_heater`, `pid_calibrate`, the three fans, `output_pin` with the display machinery rows, `adxl345` with its SPI helper, and `tmc2209` with `tmc_uart` and the whole `tmc2208` and `tmc2209` field tables. Core milestones A and B, gate milestone A (HO-G) and the mcu hand-off (HO-2) are merged into the branch.

## Verdict

Branch gate `G4 --track p3 --branch` on the clean committed tree (`GATE_PREFIX=s2-p3-io-`): `GATE G4: PASS (partial: g4 run needs motion misc, g4 compare needs motion misc, g4 labels needs motion misc, g4 thermistor needs motion misc, g4 san run needs motion misc)`. The five partial stages stay partial until the merged tree (`--track m`, which accepts none).

## Commits of the track

| Task | Commit | Subject |
|---|---|---|
| I.1 | `0f3cc0c` | thermistor numerics through pynum with the owner pairs |
| I.2 | `d178499` | tmc2208 and tmc2209 field tables with FieldHelper |
| I.3 | `aac3b92` | tmc current helper numerics through pynum |
| I.4 | `1dea268` | embedded default-sensor table and its private store |
| I.5 | `9a4e89c` | PrinterHeaters with the default sensor load and the io test rig |
| I.6 | `23a683f` | ADC temperature sensors, thermistor creation and query_adc |
| I.7 | `ed489aa` | temperature_sensor, temperature_mcu file mode and the host sensor stub |
| I.8 | `87a690e` | verify_heater and pid_calibrate constructors |
| I.9 | `406e96c` | Heater with PID and watermark control, heater_bed and setup_heater |
| I.10 | `2139ef5` | output_pin, GCodeRequestQueue and the display template rows |
| I.11 | `1348f9e` | fan, heater_fan and controller_fan constructors and ready handlers |
| I.12 | `cc349f7` | adxl345 with its SPI helper and bus name resolution |
| I.13 | `e14de8c` | tmc_uart and the tmc2209 constructor with its register image |
| I.14 | `78b8900` | io factory rows and label array complete |

## Frozen interfaces

No public header of `host/include` was added or edited by the track except `labels_io.h` (the label array). The private headers of `host/src/kc/io/` as built, one line per class:

- `thermistor.h`: `Thermistor(pullup, inline_resistor)` with `setup_coefficients`, `setup_coefficients_beta`, `calc_adc`, the accessors `c1`, `c2`, `c3` and the shell `calc_temp`; `ThermPoint`, `sorted_points` (Python tuple order) and `adc_minmax(calc_adc, min_temp, max_temp)`. Every `log`, power, `exp`, root and division goes through `pynum`.
- `sensors.h`: `TempSensor` (`setup_minmax`, `setup_callback`, `get_report_time_delta`), `SensorFactory` (`std::function<std::shared_ptr<TempSensor>(Config&)>`), `ThermistorParams`, and the declarations of the twelve module-level functions that `sensor_modules.cpp` defines (eleven sensor module `load_config` functions and `thermistor_load_config_prefix`).
- `sensors_default.h`: `DefaultSensors` (a private `ConfigStore` and `AccessTracker`), `make_default_sensors()`, `default_sensor_section_names()`.
- `heaters.h`: `HeatersUnit` (the concrete `PrinterHeaters`: `load_config`, `add_sensor_factory`, `setup_sensor`, `register_sensor`, `register_monitor`, `handle_ready`, `setup_heater`, `lookup_heater`, `sensor_factory_names`, the `available_*` lists; shells `cmd_TURN_OFF_HEATERS`, `cmd_M105`, `cmd_TEMPERATURE_WAIT`, `turn_off_all_heaters`) and the factory `heaters_load_config`. Copy operations are deleted.
- `heater.h`: `HeaterControl` (abstract; shells `temperature_update`, `check_busy`), `ControlBangBang(Config&, max_power)`, `ControlPID(Config&, max_power, smooth_time)`, `HeaterUnit` (the concrete `Heater`: the values read by `Heater.__init__`, shells `set_pwm`, `temperature_callback`, `check_busy`, `handle_shutdown`, `cmd_SET_HEATER_TEMPERATURE`), `PrinterHeaterBed` (shells `cmd_M140`, `cmd_M190`; `heater_bed.cpp`).
- `adc_temperature.h`: `QueryADC` (`register_adc`, `adc_names`, shell `cmd_QUERY_ADC`), `HelperTemperatureDiagnostics` (stores `setup_diag_minmax`), `PrinterADCtoTemperature` (`setup_minmax` is `adc_minmax` then `McuAdc::setup_adc_sample(0.001, 8, lo, hi, 4)`; `adc_range()`), `make_thermistor_sensor`.
- `temperature_sensors.h`: `PrinterSensorGeneric` (the `temperature_sensor` object), `PrinterTemperatureMCU` (the file-mode constructor), `TemperatureHost` (`create` builds the object and then calls `add_object`; the stub of contract C13).
- `heater_checks.h`: `HeaterCheck` (`verify_heater`: shells `check_event`, `heater_fault`; `handle_connect` returns at once; `handle_shutdown` does nothing while no timer exists) and `PIDCalibrate` (one command registration, shell body).
- `output_pin.h`: `GCodeRequestQueue` (shells `flush_notification`, `send_async_request`, `queue_gcode_request`; `handle_connect` looks up `toolhead`), `PrinterDisplayTemplate` and `PrinterTemplateEvaluator` (names only), `lookup_display_templates`, `lookup_template_eval`, `PrinterOutputPin` (shell `cmd_SET_PIN`) and `output_pin_load_config_prefix`.
- `fan.h`: `Fan` (shells `apply_speed`, `handle_request_restart`; a `tachometer_pin` throws `NotPortedError`), `PrinterFan`, `PrinterHeaterFan` (`handle_ready` arms the timer), `ControllerFan` (`handle_connect`, `handle_ready`); the three prefix and plain `load_config` functions.
- `spi_bus.h`: `resolve_bus_name` (the `bus.py` enumeration lookup) and `SpiUnit` (`MCU_SPI`: `from_config`, `get_oid`, `get_mcu`, `get_command_queue`; its state is shared with the config callback so the unit can move).
- `adxl345.h`: `read_axes_map`, `Adxl345` (the four `ACCELEROMETER_*` mux commands with shell bodies, `build_config`, `axes_map`, `data_rate`, `oid`; `AccelCommandHelper` is folded into it) and the two factory functions.
- `tmc_fields.h`: `FieldDef`, `RegFields`, the six table accessors (`tmc2208_registers`, `tmc2209_registers`, `tmc2208_read_registers`, `tmc2209_read_registers`, `tmc2208_fields`, `tmc2209_fields`), `tmc_signed_fields`, and `FieldHelper` (`lookup_register`, `get_field`, `set_field`, `registers`, `config_kind`). The tables are a mechanical transcription of `tmc2208.py` and `tmc2209.py`: 98 fields in 21 keys for `tmc2208`; `tmc2209` adds `COOLCONF`, `IOIN`, `SGTHRS`, `SG_RESULT` and `TCOOLTHRS` on top of the whole `tmc2208` table (26 keys, 115 fields; `tmc2209_fields()` starts from `build_fields_2208()`, as `tmc2209.py` starts from `dict(tmc2208.Fields)`). The two `tmc2208` keys `IOIN at TMC222x` and `IOIN at TMC220x` (the `at` stands for the at sign of the Klipper key) therefore stay in the `tmc2209` table beside the new `IOIN` key; `lookup_register` takes the last register that holds a field, so the nine fields of the new `IOIN` key (`enn`, `version` and the others) resolve to `IOIN`, while `sel_a`, which only the two old keys hold, resolves to `IOIN at TMC220x` (`io_tmcfields_helper_get_set` pins both).
- `tmc_current.h`: `CurrentBits`, `tmc_current_bits`, `tmc_current_from_bits`, `tmc_calc_current`, `kTmcMaxCurrent`.
- `tmc_uart.h`: `tmc_uart_baud`, `PrinterTMCUartMutexes` (registry `tmc_uart`), `lookup_tmc_uart_mutex`, `TmcUartBitbang` (oid, command queue, config callback with `config_tmcuart`; shells `reg_read`, `reg_write`), `lookup_tmc_uart_bitbang`, `TmcUartLookup`.
- `tmc2209.h`: `Tmc2209` (constructor in the order of the Python; `fields()`, `drv_status_info()`, `handle_mcu_identify`, `handle_connect`, `toff`; shells `reg_read`, `reg_write`, `do_enable`, `do_disable`, `start_checks` and the four command bodies) with the nested `VirtualPinChip` (`TMCVirtualPinHelper`).

Mapping of the contract's 6.3 unit column to these classes: `Spi` (`bus.MCU_SPI`) is `SpiUnit`; `Heater` is `HeaterUnit`; `PrinterHeaters` is `HeatersUnit`; `ControlBangBang` and `ControlPID` keep their names; `TmcCurrentHelper`, `TmcMicrostepHelper` and `TmcCommandHelper` are steps of `Tmc2209`'s constructor (anonymous-namespace functions of `tmc2209.cpp`), not classes; `CustomThermistor` (the unit text of the `thermistor` row) is `thermistor_load_config_prefix` with `make_thermistor_sensor`, not a class. The unit texts of the table rows, which D33 uses, already agree with contract Changes 17 (b).

### The 24 table rows

14 rows are `Implemented` and 10 are `Stub` (`io_factories_table_rows` pins all 24: module, status, which factory function is set, unit text). The rows, in registry-name order of `factories_io.cpp`:

| Row | Status | Factory function | Unit text |
|---|---|---|---|
| `heaters` | Implemented | `load_config` | `PrinterHeaters` |
| `query_adc` | Implemented | `load_config` | `QueryADC` |
| `adc_temperature` | Implemented | `load_config` | `PrinterADCtoTemperature` |
| `temperature_mcu` | Implemented | `load_config` | `PrinterTemperatureMCU` |
| `temperature_host` | Stub | `load_config` | `TemperatureHost` |
| `bme280`, `ds18b20`, `htu21d`, `sht3x`, `aht10`, `lm75`, `spi_temperature`, `temperature_combined` | Stub | `load_config` | `SensorFactoryStub` |
| `thermistor` | Implemented | `load_config_prefix` | `CustomThermistor` |
| `temperature_sensor` | Implemented | `load_config_prefix` | `PrinterSensorGeneric` |
| `verify_heater` | Implemented | `load_config_prefix` | `HeaterCheck` |
| `heater_bed` | Implemented | `load_config` | `PrinterHeaterBed` |
| `pid_calibrate` | Stub | `load_config` | `PIDCalibrate` |
| `output_pin` | Implemented | `load_config_prefix` | `PrinterOutputPin` |
| `fan` | Implemented | `load_config` | `PrinterFan` |
| `heater_fan`, `controller_fan` | Implemented | `load_config_prefix` | `PrinterHeaterFan`, `ControllerFan` |
| `adxl345` | Implemented | `load_config` and `load_config_prefix` | `Adxl345` |
| `tmc2209` | Implemented | `load_config_prefix` | `Tmc2209` |

### Labels

`labels_io.h` holds 39 label constants, listed in the array `kLabelsIo` (identifier rule of contract 4.4; none is one of the four shared texts, which `labels_core.h` owns). By owner: `PrinterHeaters` 6, `HelperTemperatureDiagnostics` 1, `QueryADC` 1, `PrinterSensorGeneric` 1, `Temperature_HOST` 1, `HeaterCheck` 2, `PIDCalibrate` 1, `Heater` 2, `PrinterHeaterBed` 3, `GCodeRequestQueue` 1, `DisplayTemplate` 1, `DisplayGroup` 1, `PrinterTemplateEvaluator` 1, the two lookup functions of the display machinery 2, `Fan` 1, `PrinterFan` 2, `PrinterHeaterFan` 3, `ControllerFan` 4, `TMCCommandHelper` 4, `lookup_tmc_uart_mutex` 1. Mux commands register with the owner `<anon>` (`register_mux_command`), so `adxl345` adds none. All 41 distinct `lbl::` names used under `host/src/kc/io/` are defined in `labels_io.h` or `labels_core.h` (I.14).

### The `has_get_status` flags

True: `heaters`, `temperature_sensor`, `temperature_host`, `heater_bed`, `output_pin`, `fan`, `heater_fan`, `controller_fan`, `tmc2209`. False (the Python object has no `get_status`): `query_adc`, `verify_heater`, `pid_calibrate`, `adxl345`, `tmc_uart`, `display_template`, `template_evaluator`. No class has a `get_status` body in plan 2: the flag is all the cut needs.

### `test_io_util.h`

Header-only, every type in an anonymous namespace and every function `inline`, no test names (contract 3.6, Changes 17 (a), 41). It holds `IoRig` (a `Printer` with the core, mcu and io rows and the early hooks run; `IoRig::sec` returns `Config&` to a section the rig keeps in a `std::deque<Config>`; with a dictionary the rig builds its own printer type, without one it uses `TestPrinter`), `mark`, `since`, `help_of`, the row builders `e_load`, `e_hit`, `e_add`, `e_handler`, `e_cmd`, `e_timer`, `settings_of`, `skr2_without` (a plain text edit of the skr2 dictionary, Changes 41) and the test doubles of the abstract classes of contract 4.17 that the io units consume: `FakeErrorMcu`, `FakeMacro`, `FakeEnable`, `FakeStepperEnable`, `FakeStepper`, `FakeForceMove`, `FakeToolHead`, `FakeWebHooks`. They duplicate the doubles of the other tracks' test headers by contract 3.9 and Changes 48 (file ownership, the anonymous-namespace rule and the one-executable ODR rule force it); plan 3's Task 0 may fold the shared doubles into one base-owned header. `FakeStepper` takes a `McuModel*` (the mcu track's takes a reference); `FakeWebHooks::register_endpoint` records nothing. No io file includes `mcu_testenv.h`.

## Measured numbers

The group `io_` is 61 tests (`UT all io_`, job `s2-p3-io-i15-all`, jogewindows: `61 passed, 0 failed, 0 skipped`). The four `io_thermistor_` tests ran on their own (job `s2-p3-io-i15-therm`, macstudio, aarch64): `4 passed, 0 failed, 0 skipped`. The list of the whole `kc_p3_tests` binary (job `s2-p3-io-i15-names`, jogelab-vm): 61 names start with `io_`, and none of them holds a second track token.

| File | Tests |
|---|---|
| `test_io_thermistor.cpp` (I.1: 4 `io_thermistor_`, 3 `io_ntcmath_`) | 7 |
| `test_io_tmc_fields.cpp` (I.2) | 4 |
| `test_io_tmc_current.cpp` (I.3) | 3 |
| `test_io_sensdefault.cpp` (I.4) | 3 |
| `test_io_heaters.cpp` (I.5: 1 `io_rig_`, 6 `io_heaters_`, 2 `io_ntcsection_`) | 9 |
| `test_io_adc.cpp` (I.6) | 4 |
| `test_io_temperature.cpp` (I.7, names `io_sensor_`) | 4 |
| `test_io_verify.cpp` (I.8: 2 `io_verify_`, 1 `io_pidcal_`) | 3 |
| `test_io_heater.cpp` (I.9) | 6 |
| `test_io_output_pin.cpp` (I.10) | 4 |
| `test_io_fan.cpp` (I.11) | 5 |
| `test_io_adxl.cpp` (I.12) | 3 |
| `test_io_tmc.cpp` (I.13) | 5 |
| `test_io_factories.cpp` (I.14) | 1 |
| Sum | 61 |

- Default sensors: the first `setup_sensor` call loads the 19 default sections of Klipper's `temperature_sensors.cfg` through the private tracker: 19 `load_object` rows by `PrinterHeaters.load_config`, and 16 `load_hit` rows (8 module hits by `load_config` for `adc_temperature`, `bme280`, `ds18b20`, `lm75`, `spi_temperature`, `temperature_host`, `temperature_mcu`, `temperature_combined`; 8 thermistor hits by `load_config_prefix`); `htu21d`, `sht3x` and `aht10` only look up and write no row (K3).
- Sensor factories: 33 names in registration order (25 module names, then the 8 default thermistor names), pinned by `io_heaters_factory_names`.
- The five `calc_adc` values of contract 7, bit for bit (`io_thermistor_calc_adc_values`): EPCOS at 0, 130 and 260 degrees (`0x1.f8d8034d3f359p-1`, `0x1.77435f999a5e2p-2`, `0x1.42bc73d9edf83p-5`) and ATC Semitec at 0 and 290 degrees (`0x1.f94f108463276p-1`, `0x1.461da82760c49p-6`). The three pairs (`io_thermistor_pairs`): 12005 and 32303 (heater bed), 652 and 32332 (extruder), 1290 and 32303 (the bare scenarios), with the products before `int` and `ceil` (`12005.489936119076`, `32302.115039980134`, `652.0724578938944`, `32331.87067930221`).
- The ten display rows of D31 (`io_output_pin_display_rows`), written by the first `output_pin`, between the pin's own `klippy:connect` handler and `SET_PIN`: one real `load_object gcode_macro` (owner `DisplayTemplate.__init__`), seven `load_hit` rows (three by `DisplayTemplate.__init__`, three by `DisplayGroup.__init__`, one by `PrinterTemplateEvaluator.__init__`), and two `add_object` rows (`display_template` by `lookup_display_templates`, `template_evaluator` by `lookup_template_eval`). The template names are `_heater_temperature`, `_fan_speed`, `_printing_time`, `_print_status`; the groups `_default_16x4`, `_multiextruder_16x4`, `_default_20x4`. A second `output_pin` writes only its own two rows.
- Oids taken in constructors: `SpiUnit` takes oid 0, `Adxl345` oid 1 (taken after the SPI's), and each `TmcUartBitbang` one (the first `tmc2209` takes oid 0 of the main MCU in the test rig, so the next `create_oid` returns 1; a second driver on another UART pin takes the next, two drivers on one UART pin share one). The ADC oids (`query_analog_in`) are taken later, in the config callbacks, and are compared by G4.
- The register image of `tmc2209` (`io_tmc_rows_settings_registers`, a `stepper_x` of the test config): `GCONF` 0x1c0, `SLAVECONF` 0x200, `CHOPCONF` 0x02028183, `IHOLD_IRUN` 0x00081919, `TPWMTHRS` 0xfffff, `TCOOLTHRS` 0, `COOLCONF` 0, `PWMCONF` 0xc80d0e24, `TPOWERDOWN` 0x14, `SGTHRS` 0, in this order; `DRV_STATUS` mask 3903 and error mask 62; 27 settings entries for the section. After `handle_connect` the `dedge` bit is set (`CHOPCONF` 0x22028183) and, on a shared enable pin, `toff` is saved and cleared (0x22028180).

Gate lines (jobs `s2-p3-io-g4-inputs`, `-build-7a10bed0`, `-runbuild-7a10bed0`, `-unit-7a10bed0`, `-pi`, `-san-7a10bed0`, `s2-p3-io-paths-lint`, `s2-p3-io-old-7a10bed0`; the suffix `7a10bed0` is the job-name hash of the file list, T0.9 and `kc_job_suffix`, so a changed file list gives a new name and a full build):

- `g4 inputs: 32 scenarios [ok]`, `g4 inputs: refs.sha256 holds 32 scenario keys [ok]`, `g4 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]`, `g4 inputs: 32 references hold settings.jsonl and objects.jsonl [ok]`
- `g4 build musl: kc_p3_tests [ok]`, `g4 build glibc: kc_run [ok]`
- `g4 unit io: 61 passed, 0 failed, 0 skipped [ok]`
- `g4 pi: 32 private homes built [ok]`
- `g4 thermistor unit: 4 passed, 0 failed, 0 skipped [ok]`
- `g4 san unit: 204 passed, 0 failed, 0 skipped [ok]` (the whole binary: the groups `core_`, `mcu_` and `io_` are 71, 72 and 61 tests)
- `paths kc_check_paths: ok (10 checks, 1 stubs)`, `paths clean tree`, `paths head 78b89002d036285f1f9d4a4182e5d57d56c76047`, `paths numerics_lint`, all `[ok]`
- `old`: ctest 9 of 9 pass with 0 skipped, `ph_tests` 35839, `gcode_rt_tests` 8750, `ratos_diff` 936, `gcode_rt_diff` 106, `cfg_tests` 34169 (0 failed, 0 mismatches), `nm ph::kc` none, 180 kc compile commands, all `[ok]`
- The partial notes of stages 5, 6, 7, 8 (the grep half) and 9 (the `kc_run` half): `g4 run needs motion misc`, `g4 compare needs motion misc`, `g4 labels needs motion misc`, `g4 thermistor needs motion misc`, `g4 san run needs motion misc`.

## Deviations from the contract

- `PrinterHeaters` keeps G-code ids as a name set (the Python dict maps an id to a heater; nothing reads it before plan 4).
- `error_mcu.add_clarify` is not called by `HelperTemperatureDiagnostics` (Changes 17 (c)): no abstract class for it exists and the call has no recorded effect in the cut.
- `BulkDataQueue.register_response` of the ADXL is not called: no file-mode effect and no interface for it.
- The thermistor pairs of contract 7 are checked in two halves: I.1 by the formula of `mcu.py:520-525` applied to `adc_minmax`, I.6 by the sensor's `adc_range` floats; `McuAdc`'s own arithmetic is the mcu track's `mcu_adc_thermistor_clamps` (Changes 35).
- Branches that need code outside contract 4.17 throw `NotPortedError` (Changes 17 (d)): `TMCtstepHelper` with a positive `stealthchop_threshold` or `coolstep_threshold` (site `TMCtstepHelper`, plan 4), `select_pins` of `MCU_TMC_uart_bitbang` (raised at the Python's `MCU_analog_mux` position, after the oid and the command queue), `Fan` with a `tachometer_pin` (site `FanTachometer.__init__`) and `TMCVirtualPinHelper.setup_pin` after its three `PinError` checks (plan 3: this one shell names plan 3, every other tmc shell names plan 4).
- No `FieldFormatters`: nothing in the cut formats a register.
- User `display_template`, `display_data` and `display_glyph` sections are not read; the display machinery holds the names of the default sections only.
- The `unit` text `SensorFactoryStub` is shared by eight stub rows (`bme280`, `ds18b20`, `htu21d`, `sht3x`, `aht10`, `lm75`, `spi_temperature`, `temperature_combined`); their factories throw `NotPortedError("<sensor>", 4)` when a section selects one that is not on the owner chain.
- `adc_temperature <name>` custom linear sensors have no `load_config_prefix` row (Changes 17 (d)).
- The I.1 fallback of `host/cmake/kc/p3_io.cmake` did not run: the file globs `src/kc/io` already, and `git diff --stat stage2-core -- host/include/ph/kc/units/heaters.h host/cmake/kc/p3_io.cmake` prints nothing.
- The `heater` option of `heater_fan` and `controller_fan` is recorded as the repr of the library's tuple, `('heater_bed',)` for a present value and `('extruder',)` for the default, as Klipper's `getlist` returns a tuple (I.11).
- `Thermistor::calc_temp` is a shell (plan 4) declared by I.6 (`23a683f`), outside I.1's file list, because the sensor creation of I.6 owns the class; the check sits inside `io_adc_beta_sensor`.
- `verify_heater.handle_shutdown` is a no-op while no timer exists (I.8, `87a690e`): the Python `handle_connect` returns early when the file-mode output is set, so `check_timer` stays `None` and `handle_shutdown` does nothing. Contract 6.3 lists it among the shells; the behaviour is identical in file mode, and a private `have_timer_` flag, never set before plan 4, gives the no-op a body.
- I.5 (`9a4e89c`): `IoRig::sec` returns `Config&`; `setup_heater` and `lookup_heater` first threw `NotPortedError` under their own site names (`PrinterHeaters.setup_heater` and `PrinterHeaters.lookup_heater`, plan 3), which I.9 (`406e96c`) replaced by the real bodies; `HeatersUnit::load_config` does not look up `configfile` (the table is embedded).
- I.9 (`406e96c`): the control constructors take `(Config&, max_power[, smooth_time])` instead of the Python's heater argument, because the heater is not complete while its constructor runs. `Heater._handle_shutdown` is a shell, so a real `klippy:shutdown` event throws inside that handler until plan 4; `can_extrude` is set true without a read, as in file mode.
- I.13 (`e14de8c`): `TMCErrorCheck` keeps only the `DRV_STATUS` entry (`gstat_reg_info` is stored nowhere), and the current helper's sense resistor and requested hold current are not stored (`get_status` is plan 4).
- I.12 (`cc349f7`): `SpiUnit`'s constructor also takes `Printer&` (no `McuModel::get_printer()`); a `cs_pin` chip that is not an `McuModel` throws `KcError` where the Python fails on an attribute.
- RTTI (open item for stage 4): `spi_bus.cpp` (`cc349f7`) and `tmc_uart.cpp` (`e14de8c`) use `dynamic_cast<McuModel*>` on a pin chip; the firmware build has RTTI off today, and the motion track uses `dynamic_cast` as well. Stage 4 decides between enabling RTTI and a virtual accessor on the chip.
- Constructors that register event handlers or a pin chip capturing `this` before a later throw leave them registered after a failed config: `GCodeRequestQueue` and `Fan` (`1348f9e`, a `tachometer_pin` after the queue's connect handler), `PrinterOutputPin` (`2139ef5`), `Adxl345` (`cc349f7`), `Tmc2209` (`e14de8c`, a missing stepper section or an out-of-range `run_current` after the chip registration). Harmless while a config error ends the run (nothing sends those events afterwards); an open item for plan 3, where a recovering config phase would have to unregister them.
- `sensors.h` carries the declarations of the twelve module functions, because the brief names no `sensor_modules.h`; `PrinterDisplayTemplate` and `PrinterTemplateEvaluator` live in `output_pin.h` (inside the unit).
- The test doubles of `test_io_util.h` duplicate those of the other tracks (contract Changes 48), see above.
- Contract Changes 58 to 62 live in the contract of the stage worktree; none of them changed an io file.

## Open items for plan 3 and later

Every shell below throws `NotPortedError("<Class.method>", <plan>)` when called after the config phase.

Plan 3 (homing and motion consumers): `TMCVirtualPinHelper.setup_pin`.

Plan 4 (the rest):

- `PrinterHeaters`: `cmd_TURN_OFF_HEATERS`, `cmd_M105`, `cmd_TEMPERATURE_WAIT`, `turn_off_all_heaters`; `Heater`: `set_pwm`, `temperature_callback`, `check_busy`, `_handle_shutdown`, `cmd_SET_HEATER_TEMPERATURE`; `ControlBangBang` and `ControlPID`: `temperature_update`, `check_busy`.
- Sensors: `Thermistor.calc_temp`, `PrinterADCtoTemperature.adc_callback`, `PrinterTemperatureMCU.adc_callback`, `PrinterSensorGeneric.temperature_callback`, `QueryADC.cmd_QUERY_ADC`; the factories of the eight stub sensor rows.
- `HeaterCheck.check_event` and `heater_fault` (and `handle_shutdown` once a timer can exist); `PIDCalibrate.cmd_PID_CALIBRATE`; `PrinterHeaterBed.cmd_M140` and `cmd_M190`.
- `GCodeRequestQueue`: `_flush_notification`, `send_async_request`, `queue_gcode_request`; `PrinterOutputPin.cmd_SET_PIN`.
- Fans: `Fan._apply_speed`, `Fan._handle_request_restart`, `FanTachometer.__init__`, `PrinterFan.cmd_M106` and `cmd_M107`, `PrinterHeaterFan.callback`, `ControllerFan.callback`.
- `adxl345`: the four `AccelCommandHelper.cmd_ACCELEROMETER_*` bodies and the webhooks endpoint (`BatchBulkHelper._add_api_client`); `HelperTemperatureDiagnostics`' `add_clarify` and the ADXL's `BulkDataQueue.register_response`.
- TMC: `MCU_TMC_uart.get_register` and `set_register`, `MCU_TMC_uart_bitbang.reg_read`, `reg_write` and `select_pins`, `TMCCommandHelper._handle_sync_mcu_pos`, `_do_enable`, `_do_disable`, the four command bodies, `TMCErrorCheck.start_checks`, `TMCtstepHelper` with a positive velocity, and the `get_status` bodies of every class whose flag is true.

## What G4 stages 5 to 8 still have to confirm on the merged tree

The branch gate runs stages 5 to 8 and the `kc_run` half of stage 9 as partial notes: they need `kc_run` with the motion and misc units, so they run first on the merged tree. There they must confirm what the unit tests cannot, the contents of the Klipper reference:

- Stage 5 (`run`): every one of the 32 scenarios ends `startable=true` with the unit constructors in place of the shells.
- Stage 6 (`compare`): the callback lines of every io unit in class C against the reference: `config_spi` or `config_spi_without_cs`, the SPI bus line, `config_adxl345` and the restart `query_adxl345`, `config_tmcuart`, the PWM and digital-out lines of the heaters, fans and `output_pin`s, and every `query_analog_in` line; the `settings.jsonl` and `objects.jsonl` of the 904 and 278 lines of `c00`; the E rows (the 19 default-sensor `load_object` rows at the slot of the first `setup_sensor` caller, the ten display rows, the registrations of each unit) and the K rows before `config_end`. The unit tests pin rows and settings against the brief's expected values, not against the re-keyed tape (I.5).
- Stage 7 (`labels`): every label the reference registers in the io scope is in `kLabelsIo`.
- Stage 8 (`thermistor`): the `query_analog_in` lines of contract 8.2 row 8 on both sides, one match each: `c00` oid 18 (min 12005, max 32303) and oid 26 (min 652, max 32332), `m01` oid 13 (min 1290, max 32303), all with `range_check_count=4`; the `temperature_mcu` ADC of `c00` (oid 16) takes `min_value=0 max_value=32760 range_check_count=0`.
- Stage 9 (`san run`): `kc_run` under ASan and UBSan writes the same bytes for `c00` and `m01` as the plain build.
