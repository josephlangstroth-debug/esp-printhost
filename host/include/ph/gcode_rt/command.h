// SPDX-License-Identifier: GPL-3.0-only
// The G-code command line as Klipper's gcode.py parses it: parse_line (gcode.py:191-207), ParamMap
// (an insertion-ordered Python dict) and GCodeCommand (gcode.py:11-85, with _get_extended_params).
// Documented deviation (test parse_nonascii_documented_deviation): upper() and strip() are ASCII-only
// here, Python's act on Unicode.
#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ph::gc {

// Klipper's gcode.CommandError
// The message is kept as a std::string beside what(): a Python string may hold a NUL byte (a parameter value can, in
// the text of an error that quotes it), and what() is a C string that stops there.
struct CommandError : std::runtime_error {
    explicit CommandError(const std::string& msg) : std::runtime_error(msg), text_(msg) {}
    explicit CommandError(const char* msg) : std::runtime_error(msg), text_(msg) {}
    const std::string& text() const { return text_; }

private:
    std::string text_;
};
// Klipper's configfile.error / printer.config_error
struct ConfigError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// A Python dict[str, str]: an existing key keeps its position and takes the new value.
class ParamMap {
public:
    const std::string* find(std::string_view key) const;
    void set(std::string key, std::string value);
    bool erase(std::string_view key);
    void clear() { items_.clear(); }
    size_t size() const { return items_.size(); }
    const std::vector<std::pair<std::string, std::string>>& items() const { return items_; }

private:
    std::vector<std::pair<std::string, std::string>> items_;
};

class GCodeCommand {
public:
    using RespondFn = std::function<void(const std::string&)>;
    // respond_raw may be empty (messages are then dropped)
    GCodeCommand(std::string command, std::string commandline, ParamMap params, bool need_ack,
                 RespondFn respond_raw);

    const std::string& command() const { return command_; }
    void set_command(std::string c) { command_ = std::move(c); }
    const std::string& commandline() const { return commandline_; }
    ParamMap& params() { return params_; }
    const ParamMap& params() const { return params_; }
    // get_raw_command_parameters(): the text after the command, keeping case and a trailing comment
    std::string rawparams() const;

    bool need_ack() const { return need_ack_; }
    // true once (and only if need_ack), sending "ok" or "ok <msg>"; an empty msg counts as none
    bool ack(const std::string& msg = "");
    void respond_raw(const std::string& msg) const;
    // "// " before every stripped line of the stripped message (GCodeDispatch.respond_info)
    void respond_info(const std::string& msg) const;

    // _get_extended_params: re-reads rawparams() with shell quoting; throws CommandError
    // "Malformed command '<commandline>'" on a token without '=' or an unterminated quote
    // (the params are left untouched then)
    void reparse_extended();

    // The get family; errors are CommandError with the messages of gcode.py:54-85.
    std::string get(const std::string& name) const;                    // missing -> error
    std::optional<std::string> get_opt(const std::string& name) const;  // get(name, None)
    int64_t get_int(const std::string& name, std::optional<int64_t> minval = {},
                    std::optional<int64_t> maxval = {}) const;
    // dflt is returned unconverted and unchecked when the parameter is absent
    int64_t get_int_or(const std::string& name, int64_t dflt, std::optional<int64_t> minval = {},
                       std::optional<int64_t> maxval = {}) const;
    // Bounds are formatted with Python's float repr in messages. (Klipper prints an int bound as an
    // int; callers that pass integral bounds in Python are formatted as "5.0" here.)
    double get_float(const std::string& name, std::optional<double> minval = {},
                     std::optional<double> maxval = {}, std::optional<double> above = {},
                     std::optional<double> below = {}) const;
    double get_float_or(const std::string& name, double dflt, std::optional<double> minval = {},
                        std::optional<double> maxval = {}, std::optional<double> above = {},
                        std::optional<double> below = {}) const;

private:
    [[noreturn]] void fail(const std::string& what) const;
    int64_t int_value(const std::string& name, const std::string& raw, std::optional<int64_t> minval,
                      std::optional<int64_t> maxval) const;
    double float_value(const std::string& name, const std::string& raw, std::optional<double> minval,
                       std::optional<double> maxval, std::optional<double> above,
                       std::optional<double> below) const;

    std::string command_, commandline_;
    ParamMap params_;
    bool need_ack_;
    RespondFn respond_raw_;
};

struct ParsedLine {
    std::string cmd;
    ParamMap params;
    std::string origline;  // the stripped line, comment included
};

// gcode.py:191-207 as a literal port without regex: strip, cut at the first ';', ASCII-upper, split
// like re.split('([A-Z_]+|[A-Z*])'), skip a leading line number N, cmd = the first three parts
// stripped, params = token -> stripped following text (a repeated token keeps its first position).
ParsedLine parse_line(std::string_view raw);

// str.upper() for ASCII letters only
std::string py_upper_ascii(std::string_view s);
// str.strip(): ASCII whitespace as Python's isspace() has it (space, \t..\r, \x1c-\x1f)
std::string_view py_strip(std::string_view s);
// GCodeDispatch.is_traditional_gcode (gcode.py:111-118)
bool is_traditional_gcode(std::string_view cmd);

}  // namespace ph::gc
