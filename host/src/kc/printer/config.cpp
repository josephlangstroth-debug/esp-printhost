// SPDX-License-Identifier: GPL-3.0-only
// Config (contract 4.8): Klipper's ConfigWrapper for kc code. Every getter forwards to the ph::cfg wrapper inside translate_errors and returns its PyVal
// unchanged; getsection and get_prefix_sections wrap the library's wrappers with the same printer. No logic of its own.
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include <utility>

namespace ph::kc {

Config::Config(Printer& printer, ph::cfg::ConfigWrapper wrapper) : printer_(&printer), wrapper_(std::move(wrapper)) {}

Printer& Config::get_printer() const { return *printer_; }

const std::string& Config::get_name() const { return wrapper_.get_name(); }

PyVal Config::get(std::string_view option, const Dflt& d, bool note_valid) {
    return translate_errors([&] { return wrapper_.get(option, d, note_valid); });
}

PyVal Config::getint(std::string_view option, const Dflt& d, std::optional<PyNum> minval, std::optional<PyNum> maxval, bool note_valid) {
    return translate_errors([&] { return wrapper_.getint(option, d, minval, maxval, note_valid); });
}

PyVal Config::getfloat(std::string_view option, const Dflt& d, std::optional<PyNum> minval, std::optional<PyNum> maxval, std::optional<PyNum> above,
                       std::optional<PyNum> below, bool note_valid) {
    return translate_errors([&] { return wrapper_.getfloat(option, d, minval, maxval, above, below, note_valid); });
}

PyVal Config::getboolean(std::string_view option, const Dflt& d, bool note_valid) {
    return translate_errors([&] { return wrapper_.getboolean(option, d, note_valid); });
}

PyVal Config::getchoice(std::string_view option, const std::vector<std::pair<PyVal, PyVal>>& choices, const Dflt& d, bool note_valid) {
    return translate_errors([&] { return wrapper_.getchoice(option, choices, d, note_valid); });
}

PyVal Config::getlists(std::string_view option, const Dflt& d, const std::vector<std::string>& seps, std::optional<int> count, ElemKind elem,
                       bool note_valid) {
    return translate_errors([&] { return wrapper_.getlists(option, d, seps, count, elem, note_valid); });
}

PyVal Config::getlist(std::string_view option, const Dflt& d, std::string sep, std::optional<int> count, bool note_valid) {
    return translate_errors([&] { return wrapper_.getlist(option, d, std::move(sep), count, note_valid); });
}

PyVal Config::getintlist(std::string_view option, const Dflt& d, std::string sep, std::optional<int> count, bool note_valid) {
    return getlists(option, d, {std::move(sep)}, count, ElemKind::Int, note_valid);
}

PyVal Config::getfloatlist(std::string_view option, const Dflt& d, std::string sep, std::optional<int> count, bool note_valid) {
    return getlists(option, d, {std::move(sep)}, count, ElemKind::Float, note_valid);
}

Config Config::getsection(std::string_view name) const {
    return translate_errors([&] { return Config(*printer_, wrapper_.getsection(name)); });
}

bool Config::has_section(std::string_view name) const {
    return translate_errors([&] { return wrapper_.has_section(name); });
}

std::vector<Config> Config::get_prefix_sections(std::string_view prefix) const {
    return translate_errors([&] {
        std::vector<Config> out;
        for (ph::cfg::ConfigWrapper& w : wrapper_.get_prefix_sections(prefix)) out.emplace_back(*printer_, std::move(w));
        return out;
    });
}

std::vector<std::string> Config::get_prefix_options(std::string_view prefix) const {
    return translate_errors([&] { return wrapper_.get_prefix_options(prefix); });
}

void Config::deprecate(std::string_view option, std::optional<std::string> value) {
    translate_errors([&] { wrapper_.deprecate(option, std::move(value)); });
}

ph::cfg::ConfigWrapper& Config::raw() { return wrapper_; }

}  // namespace ph::kc
