// SPDX-License-Identifier: GPL-3.0-only
// The printer objects that touch pins, run over a loaded configuration (design 7): board_pins (extras/board_pins.py, 27 lines) and the
// [mcu] reads of mcu.py:550-600, in klippy.py's order (klippy.py:90-127, mcu.py:1013-1020). Every other module is phase 2.
#pragma once
#include "ph/cfg/diag.h"
#include "ph/cfg/pins.h"
#include "ph/cfg/store.h"
#include "ph/cfg/wrapper.h"

#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ph::cfg {

// board_pins.py:7-21 with the same getter order: getlist('mcu', default ('mcu',)), get_pin_resolver for each name, then options =
// ["aliases"] + get_prefix_options("aliases_"), each read by getlists(opt, required, seps ('=', ','), count 2). A value that starts
// with '<' and ends with '>' reserves the NAME on every listed chip, any other value is an alias. Throws ConfigError or PinError.
void load_board_pins(ConfigWrapper& config, PinSpace& pins);

// MCU.__init__ of one [mcu] or [mcu X] section (`config` is that section's wrapper), mcu.py:550-600 getter order: canbus_uuid
// (default None); with it canbus_interface (default 'can0'); else serial (required) and, unless the serial starts with /dev/rpmsg_
// or /tmp/klipper_host_, baud (getint default 250000, minval 2400); then, when baud was read, restart_method (getchoice over
// [None, 'arduino', 'cheetah', 'command', 'rpi_usb'], default None); then register_chip(name without a leading 'mcu ');
// then max_stepper_error (getfloat default 0.000025, minval 0.). The chip is Absent when the serial is a host-side or rpmsg
// device or when canbus_uuid is present (design 11.1), UartMcu otherwise. Throws ConfigError or PinError.
void load_mcu(ConfigWrapper& config, PinSpace& pins);

// The first word of str.split() of a section name (klippy.py load_object picks the module by it); empty when the name is all whitespace.
std::string py_first_word(std::string_view name);

// str.split() with no argument: the words of `name` separated by runs of Python whitespace (invalid UTF-8 is never whitespace).
std::vector<std::string> py_split_words(std::string_view name);

// klippy.py:92-94 (load_object): the module of a section is the first word of section.split(). A section of only whitespace
// (`[ ]`) is IndexError in Klipper: a K-class Error diag `section.no-module-name`, klipper_text "list index out of range", section
// set (design R26 amendment); nullopt is returned and a caller skips the section.
std::optional<std::string> section_module(std::string_view section, LoadReport& report);

// Runs one module and turns its ConfigError or PinError into an Error Diag (code "module.error", klipper_text = what(), section set).
struct ModuleRunner {
    LoadReport& report;
    template <class F>
    bool run(const std::string& section, F&& f) {
        try {
            f();
            return true;
        } catch (const ConfigError& e) {
            add(section, e.what());
        } catch (const PinError& e) {
            add(section, e.what());
        }
        return false;
    }

  private:
    void add(const std::string& section, const char* what) {
        Diag d;
        d.sev = Sev::Error;
        d.code = "module.error";
        d.klipper_text = what;
        d.text = what;
        d.section = section;
        report.add(std::move(d));
    }
};

// [mcu] first, then every section starting with 'mcu ' in order, then every other section in first-appearance order through its
// module (here only board_pins: a section whose first word, by str.split(), is board_pins). A module that throws adds a Diag and the
// next one still runs (Klipper stops at the first). `objects` receives the names of the objects that were created: 'mcu', 'mcu X',
// 'board_pins X'. A missing [mcu] is the error of its first required getter, as in Klipper ("Option 'serial' in section 'mcu' must
// be specified").
void load_pin_objects(const ConfigStore&, AccessTracker&, PinSpace&, LoadReport&, std::set<std::string>& objects);

}  // namespace ph::cfg
