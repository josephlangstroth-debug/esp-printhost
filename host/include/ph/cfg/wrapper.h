// SPDX-License-Identifier: GPL-3.0-only
// ConfigWrapper of Klipper's configfile.py:18-141 over a ConfigStore: typed getters with the same defaults, bounds, access
// recording and error texts, the access tracker, and the deprecation log of PrinterConfig (configfile.py:499-519).
#pragma once
#include "ph/cfg/pyval.h"
#include "ph/cfg/store.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ph::cfg {

struct ConfigError : std::runtime_error {  // configparser.Error; what() == str(e)
    using std::runtime_error::runtime_error;
};

// access_tracking: an insertion-ordered dict keyed by (section.lower(), option.lower()); re-assigning a key keeps its first position.
class AccessTracker {
  public:
    void note(std::string_view section, std::string_view option, PyVal v);  // keys lower-cased (ASCII)
    const std::vector<std::pair<std::pair<std::string, std::string>, PyVal>>& items() const { return items_; }
    bool contains(std::string_view section_lower, std::string_view option_lower) const;
    void clear();

  private:
    std::vector<std::pair<std::pair<std::string, std::string>, PyVal>> items_;
    std::unordered_map<std::string, size_t> index_;  // section + '\0' + option
};

// PrinterConfig.runtime_warning / deprecate (configfile.py:499-519).
class DeprecationLog {
  public:
    struct Warning {
        std::string type;  // "runtime_warning", "deprecated_option", "deprecated_value"
        std::string message;
        std::string section, option;
        std::optional<std::string> value;
    };
    void runtime_warning(std::string msg);
    // Same key and same msg: no change; same key, new msg: replaced IN PLACE (dict order).
    void deprecate(std::string section, std::string option, std::optional<std::string> value, std::string msg);
    const std::vector<Warning>& status_warnings() const { return status_; }  // runtime warnings, then the deprecation records in dict order

  private:
    struct Rec {
        std::string section, option;
        std::optional<std::string> value;
        std::string msg;
    };
    void rebuild();
    std::vector<Warning> runtime_;
    std::vector<Rec> recs_;
    std::vector<Warning> status_;
};

enum class ElemKind { Str, Int, Float };

class ConfigWrapper {
  public:
    ConfigWrapper(const ConfigStore&, AccessTracker&, std::string section, DeprecationLog* dep = nullptr);
    const std::string& get_name() const { return section_; }
    PyVal get(std::string_view option, const Dflt& d = std::nullopt, bool note_valid = true);
    PyVal getint(std::string_view option, const Dflt& d = std::nullopt, std::optional<PyNum> minval = {}, std::optional<PyNum> maxval = {},
                 bool note_valid = true);
    PyVal getfloat(std::string_view option, const Dflt& d = std::nullopt, std::optional<PyNum> minval = {}, std::optional<PyNum> maxval = {},
                   std::optional<PyNum> above = {}, std::optional<PyNum> below = {}, bool note_valid = true);
    PyVal getboolean(std::string_view option, const Dflt& d = std::nullopt, bool note_valid = true);
    // choices: (key, mapped value) in order; keys are Str or Int (`type(list(choices.keys())[0]) == int` picks getint, else get); a None key is allowed.
    PyVal getchoice(std::string_view option, const std::vector<std::pair<PyVal, PyVal>>& choices, const Dflt& d = std::nullopt,
                    bool note_valid = true);
    PyVal getlists(std::string_view option, const Dflt& d, const std::vector<std::string>& seps, std::optional<int> count, ElemKind elem,
                   bool note_valid = true);  // a tuple, nested once per extra separator
    PyVal getlist(std::string_view option, const Dflt& d = std::nullopt, std::string sep = ",", std::optional<int> count = {},
                  bool note_valid = true);  // getintlist, getfloatlist alike through getlists
    ConfigWrapper getsection(std::string_view section) const;
    bool has_section(std::string_view section) const;
    std::vector<ConfigWrapper> get_prefix_sections(std::string_view prefix) const;  // sections() order, startswith
    std::vector<std::string> get_prefix_options(std::string_view prefix) const;     // options(section) order, [DEFAULT] keys included; a missing section throws ConfigError
    void deprecate(std::string_view option, std::optional<std::string> value = {});
    Origin where(std::string_view option) const;  // host-side messages only; {0,0} when the option is absent

  private:
    struct Bounds {
        std::optional<PyNum> minval, maxval, above, below;
    };
    template <class Parser>
    PyVal get_wrapper(Parser parser, std::string_view option, const Dflt& d, const Bounds& b, bool note_valid);
    const ConfigStore* store_;
    AccessTracker* tracker_;
    std::string section_;
    DeprecationLog* dep_;
};

}  // namespace ph::cfg
