# RatOS on the ESP32-S3 for the V-Minion: findings and build plan

Written 2026-11-26. Hardware: Freenove FNK0104B (ESP32-S3, 16 MB flash, 8 MB PSRAM, 2.8" touch), Rat Rig V-Minion, BTT SKR 2 with STM32F429, linked through the ESP's 4-pin UART socket.

Decisions already made: RatOS runs on the ESP itself. No separate host computer, and the ESP is not a front end for one.

Full evidence, with file and line references, is in `research-2026-11-26/` (two JSON files, the real RatOS config set that was fetched, and the board schematic).

## 1. What "full RatOS" is, and what the chip can hold

RatOS 2.1.0 (released 2026-03-05, configurator updates up to 2.1.3) is a 2 GB Debian image. Its moving parts:

| RatOS piece | What it is | On the ESP32-S3 |
|---|---|---|
| Linux, Python klippy, Python Moonraker | The actual Klipper host and API server | Cannot run. 8 MB of RAM, no MMU, no Python or Node. Has to be a C++ equivalent. |
| RatOS config and macros | 30 text files for a V-Minion + SKR 2 (6,339 lines, 198 macros, 2,373 template tags) | The real files can live on the ESP unchanged. The ESP host must learn to read and run them. |
| RatOS Klipper extensions | 6 Python files a stock V-Minion loads (2,332 lines) | Must be ported to C++. |
| Mainsail + RatOS theme | Static web app, 3.1 MB gzipped | The real thing can be served from the ESP unchanged. It needs a Moonraker-compatible API behind it. |
| RatOS Configurator | Node/Next.js wizard that generates printer.cfg and flashes boards | Cannot run on the ESP. Its output can be generated once on the laptop with RatOS's own code and loaded onto the ESP. |
| G-code post-processor | Node CLI run at print start | Port the needed part to C++ or use RatOS's bypass setting. |
| Input-shaper graphs, update manager, webcam, timelapse, KlipperScreen | Shell scripts, Python/numpy, Linux services | Cannot exist on the ESP. |
| Beacon, VAOC, IDEX extensions | Extra Python | Not used by a stock V-Minion. |

So the closest thing to full RatOS that can exist on this chip is: **the real RatOS files and the real Mainsail interface, run by a C++ engine on the ESP that behaves like Klipper and Moonraker.** The Linux image itself cannot boot there.

## 2. What is on the board today (Gemini's build)

- Firmware `0.1.0-ratos`: the upstream "Skipper Flipper" experimental host (it has homed and run a file in mid-air on a different board, and has never printed a part) plus 163 lines of C++ that reuse ten RatOS command names.
- It cannot load any real RatOS file: `[include]` is an error and any macro containing `{` is refused.
- Its V-Minion config is wrong against the real RatOS definitions for the SKR 2 F429:
  - X and Y directions are swapped. Homing would run both axes away from their endstops for up to 270 mm.
  - Part-cooling and hotend fan pins are swapped (RatOS: part cooling PB7, hotend PB6).
  - Extruder direction is not inverted as RatOS has it.
  - PID values, probe offsets, input-shaper frequencies and pressure advance were invented.
- The web side answers 7 of the 72 calls Mainsail makes and reports "ready" while the link is in error.
- No authentication on the G-code console, config editor or firmware update, and an always-on access point with the upstream default password.
- The home Wi-Fi password is compiled into `firmware/esp32s3/main/settings.c`.
- Built for 8 MB flash on a 16 MB chip; no file system for config folders or a web bundle.
- Every "verified" result in Gemini's report ran with nothing attached. Its check script printed "UART Link Active: True" while the log said no board answered.

**Do not connect this firmware to the printer.**

## 3. Size and risk, plainly

- The research estimate for the config and macro engine alone is 20 to 30 weeks of work for one experienced developer, and 15,000 to 25,000 lines of new C++. The Mainsail API is another 3,000 to 5,000 lines. These are judgments, not measurements.
- The motion engine underneath is unproven. It has never printed a part and never run on an STM32 board. Loading real RatOS files does not change that. First prints will be a bring-up of that engine, done carefully and in steps.
- No one has done this before. Nothing was found that runs Klipper macros or serves Mainsail from a microcontroller.

## 4. Build stages

Each stage ends in a test that passes or fails.

**Stage 0. Make the base safe and repeatable.**
Work on a branch. Move the Wi-Fi password out of the source. 16 MB flash layout with a file-system partition. Remove Gemini's imitation macros and its wrong config. Builds run on the jogelab cluster, not the laptop.

**Stage 1. Prove the hardest part on the PC.**
Add a template engine to the portable host (starting from llama.cpp's MIT-licensed Jinja code, retargeted to Klipper's `{ }` syntax) and the macro runtime: parameters, variables, `rename_existing`, nesting, delayed G-code, saved variables.
Test: all 198 real RatOS macros render the same text as real Python Jinja2 given the same printer state.

**Stage 2. Load the real RatOS V-Minion config unchanged.**
Generate `printer.cfg` and `RatOS.cfg` with RatOS's own generator for V-Minion + SKR 2 F429 + LGX Lite. Config loader with includes and board pin aliases. The printer objects and built-in commands the macros use. C++ ports of the RatOS extensions.
Test: real Klipper (RatOS's pinned version) and the ESP host, fed the same START_PRINT, small print and END_PRINT, send the same commands to the board.

**Stage 3. Real Mainsail from the ESP.**
Static file server and the Moonraker-compatible API (about 25 methods, a small database, file manager, temperature and console history). Add authentication.
Test: unmodified Mainsail loads from the ESP, leaves "Initializing", and shows temperatures, macros, files and console.

**Stage 4. Bench test on the ESP, no printer.**
Full START_PRINT dry run against the on-chip stand-in board. Touchscreen shows status and the ESP temperature.

**Stage 5. The SKR 2 and the printer.**
Build Klipper for the SKR 2 F429 with the UART on the TFT header (RatOS's stock build is USB-only). Wiring and first-power checklist. Then bring-up with you at the machine: one axis, one endstop, one heater at a time.

## 5. Facts for the hookup (not yet needed)

- ESP UART socket, from the LCDWIKI ES3C28P schematic: pin 1 switched +5 V (from USB), pin 2 GND, pin 3 TXD0, pin 4 RXD0. That these are GPIO43/44 is likely but not confirmed from a primary source. Check with a meter before making a cable.
- SKR 2 TFT header, in order: +5V, GND, PA9 (TX1), PA10 (RX1), RST. 3.3 V logic.
- ESP TX goes to SKR PA10, ESP RX to SKR PA9, GND to GND. Leave both 5 V pins unconnected while the ESP is on USB power.
- Early SKR 2 boards (Rev A) had a hardware fault that destroyed drivers. How to identify one was not established; check before powering drivers.
- Open question: which driver socket the extruder is on. RatOS's own files disagree with each other (E0: PD15/PD14/PC7/PC6, or E1: PD11/PD10/PD13/PD12).
