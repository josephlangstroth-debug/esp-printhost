// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "ph/cfg/wrapper.h"
#include <ph/kc/pyval.h>
namespace ph::kc {
class Printer;
// Klipper's ConfigWrapper (configfile.py:18-141) for kc code. A thin layer over ph::cfg::ConfigWrapper (Klipper's defaults, bounds, recording, texts,
// verified by the loader's gates, docs/dev/config-loader-as-built.md): every getter forwards and returns the library's PyVal unchanged; a ph::cfg::ConfigError becomes kc::ConfigError with
// the same text (translate_errors). Defaults are typed literals (D16). Readers of the access tracker: none; `note_valid = false` reads record nothing.
class Config {
public:
    Config(Printer& printer, ph::cfg::ConfigWrapper wrapper);
    Printer& get_printer() const;                           // config.get_printer()
    const std::string& get_name() const;
    PyVal get(std::string_view option, const Dflt& d = std::nullopt, bool note_valid = true);
    PyVal getint(std::string_view option, const Dflt& d = std::nullopt, std::optional<PyNum> minval = {}, std::optional<PyNum> maxval = {}, bool note_valid = true);
    PyVal getfloat(std::string_view option, const Dflt& d = std::nullopt, std::optional<PyNum> minval = {}, std::optional<PyNum> maxval = {},
                   std::optional<PyNum> above = {}, std::optional<PyNum> below = {}, bool note_valid = true);
    PyVal getboolean(std::string_view option, const Dflt& d = std::nullopt, bool note_valid = true);
    PyVal getchoice(std::string_view option, const std::vector<std::pair<PyVal, PyVal>>& choices, const Dflt& d = std::nullopt, bool note_valid = true);
    PyVal getlists(std::string_view option, const Dflt& d, const std::vector<std::string>& seps, std::optional<int> count, ElemKind elem, bool note_valid = true);
    PyVal getlist(std::string_view option, const Dflt& d = std::nullopt, std::string sep = ",", std::optional<int> count = {}, bool note_valid = true);
    PyVal getintlist(std::string_view option, const Dflt& d = std::nullopt, std::string sep = ",", std::optional<int> count = {}, bool note_valid = true);    // getlists(..., ElemKind::Int)
    PyVal getfloatlist(std::string_view option, const Dflt& d = std::nullopt, std::string sep = ",", std::optional<int> count = {}, bool note_valid = true);  // ElemKind::Float
    Config getsection(std::string_view name) const;         // no existence check
    bool has_section(std::string_view name) const;          // records nothing (F2a 7 item 15)
    std::vector<Config> get_prefix_sections(std::string_view prefix) const;
    std::vector<std::string> get_prefix_options(std::string_view prefix) const;
    void deprecate(std::string_view option, std::optional<std::string> value = {});
    ph::cfg::ConfigWrapper& raw();                          // for ph_cfg functions that take a ConfigWrapper (load_mcu, load_board_pins, read_macro_spec)
private:
    Printer* printer_;
    ph::cfg::ConfigWrapper wrapper_;
};
}
