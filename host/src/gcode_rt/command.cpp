// SPDX-License-Identifier: GPL-3.0-only
#include "ph/gcode_rt/command.h"

#include "ph/gcode_rt/py_num.h"
#include "ph/gcode_rt/shlex.h"

namespace ph::gc {

namespace {

inline bool py_isspace(char c) { return (c >= '\t' && c <= '\r') || (c >= 0x1c && c <= 0x1f) || c == ' '; }
inline bool is_upper(char c) { return c >= 'A' && c <= 'Z'; }

}  // namespace

std::string py_upper_ascii(std::string_view s) {
    std::string r(s);
    for (char& c : r)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return r;
}

std::string_view py_strip(std::string_view s) {
    size_t b = 0, e = s.size();
    while (b < e && py_isspace(s[b])) b++;
    while (e > b && py_isspace(s[e - 1])) e--;
    return s.substr(b, e - b);
}

bool is_traditional_gcode(std::string_view cmd) {
    // cmd.upper().split()[0]; float(cmd[1:]); cmd[0].isupper() and cmd[1].isdigit()
    std::string up = py_upper_ascii(cmd);
    size_t b = 0;
    while (b < up.size() && py_isspace(up[b])) b++;
    if (b == up.size()) return false;  // IndexError
    size_t e = b;
    while (e < up.size() && !py_isspace(up[e])) e++;
    std::string_view tok(up.data() + b, e - b);
    double v;
    if (tok.size() < 1 || !py_float(tok.substr(1), v)) return false;
    if (tok.size() < 2) return false;  // cmd[1] IndexError (float('') already failed above)
    return is_upper(tok[0]) && tok[1] >= '0' && tok[1] <= '9';
}

// ------------------------------------------------------------------ ParamMap

const std::string* ParamMap::find(std::string_view key) const {
    for (const auto& kv : items_)
        if (kv.first == key) return &kv.second;
    return nullptr;
}

void ParamMap::set(std::string key, std::string value) {
    for (auto& kv : items_)
        if (kv.first == key) {
            kv.second = std::move(value);
            return;
        }
    items_.emplace_back(std::move(key), std::move(value));
}

bool ParamMap::erase(std::string_view key) {
    for (size_t i = 0; i < items_.size(); i++)
        if (items_[i].first == key) {
            items_.erase(items_.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
    return false;
}

// ------------------------------------------------------------------ parse_line

ParsedLine parse_line(std::string_view raw) {
    ParsedLine r;
    std::string_view line = py_strip(raw);
    r.origline = std::string(line);
    size_t cpos = line.find(';');
    if (cpos != std::string_view::npos) line = line.substr(0, cpos);
    std::string up = py_upper_ascii(line);

    // re.split('([A-Z_]+|[A-Z*])', up): text, token, text, token, ..., text
    std::vector<std::string> parts;
    size_t textstart = 0, j = 0;
    const size_t n = up.size();
    while (j < n) {
        char ch = up[j];
        size_t tokend;
        if (ch == '*') {
            tokend = j + 1;
        } else if (is_upper(ch) || ch == '_') {
            tokend = j + 1;
            while (tokend < n && (is_upper(up[tokend]) || up[tokend] == '_')) tokend++;
        } else {
            j++;
            continue;
        }
        parts.push_back(up.substr(textstart, j - textstart));
        parts.push_back(up.substr(j, tokend - j));
        textstart = j = tokend;
    }
    parts.push_back(up.substr(textstart));

    auto at = [&](size_t i) -> const std::string& {
        static const std::string empty;
        return i < parts.size() ? parts[i] : empty;
    };
    std::string joined;
    if (at(0) == "" && at(1) == "N") {
        joined = at(3) + at(4);  // skip a line number at the start
    } else {
        joined = at(0) + at(1) + at(2);
    }
    r.cmd = std::string(py_strip(joined));
    for (size_t i = 1; i < parts.size(); i += 2) {
        r.params.set(parts[i], std::string(py_strip(parts[i + 1])));
    }
    return r;
}

// ------------------------------------------------------------------ GCodeCommand

GCodeCommand::GCodeCommand(std::string command, std::string commandline, ParamMap params, bool need_ack,
                           RespondFn respond_raw)
    : command_(std::move(command)),
      commandline_(std::move(commandline)),
      params_(std::move(params)),
      need_ack_(need_ack),
      respond_raw_(std::move(respond_raw)) {}

std::string GCodeCommand::rawparams() const {
    const std::string& origline = commandline_;
    const long olen = static_cast<long>(origline.size());
    long param_start = static_cast<long>(command_.size());
    long param_end = olen;
    auto slice = [&](long b, long e) -> std::string {
        if (b < 0) b = 0;
        if (e > olen) e = olen;
        if (b >= e) return "";
        return origline.substr(static_cast<size_t>(b), static_cast<size_t>(e - b));
    };
    if (py_upper_ascii(slice(0, param_start)) != command_) {
        // skip any gcode line number and ignore a trailing checksum
        size_t f = py_upper_ascii(origline).find(command_);
        param_start += f == std::string::npos ? -1 : static_cast<long>(f);
        size_t end = origline.rfind('*');
        if (end != std::string::npos) {
            std::string tail = origline.substr(end + 1);
            bool digits = !tail.empty();
            for (char c : tail)
                if (c < '0' || c > '9') digits = false;
            if (digits) param_end = static_cast<long>(end);
        }
    }
    std::string first = slice(param_start, param_start + 1);
    if (!first.empty() && py_isspace(first[0])) param_start += 1;
    return slice(param_start, param_end);
}

bool GCodeCommand::ack(const std::string& msg) {
    if (!need_ack_) return false;
    respond_raw(msg.empty() ? std::string("ok") : "ok " + msg);
    need_ack_ = false;
    return true;
}

void GCodeCommand::respond_raw(const std::string& msg) const {
    if (respond_raw_) respond_raw_(msg);
}

void GCodeCommand::respond_info(const std::string& msg) const {
    std::string_view whole = py_strip(msg);
    std::string out = "// ";
    size_t pos = 0;
    while (true) {
        size_t nl = whole.find('\n', pos);
        std::string_view ln = whole.substr(pos, nl == std::string_view::npos ? std::string_view::npos : nl - pos);
        out.append(py_strip(ln));
        if (nl == std::string_view::npos) break;
        out += "\n// ";
        pos = nl + 1;
    }
    respond_raw(out);
}

void GCodeCommand::reparse_extended() {
    std::vector<std::string> toks;
    const std::string bad = "Malformed command '" + commandline_ + "'";
    if (!shlex_split(rawparams(), toks)) throw CommandError(bad);
    ParamMap np;
    for (const auto& t : toks) {
        size_t eq = t.find('=');
        if (eq == std::string::npos) throw CommandError(bad);
        np.set(py_upper_ascii(std::string_view(t).substr(0, eq)), t.substr(eq + 1));
    }
    params_ = std::move(np);
}

void GCodeCommand::fail(const std::string& what) const {
    throw CommandError("Error on '" + commandline_ + "': " + what);
}

std::string GCodeCommand::get(const std::string& name) const {
    const std::string* v = params_.find(name);
    if (!v) fail("missing " + name);
    return *v;
}

std::optional<std::string> GCodeCommand::get_opt(const std::string& name) const {
    const std::string* v = params_.find(name);
    if (!v) return std::nullopt;
    return *v;
}

int64_t GCodeCommand::int_value(const std::string& name, const std::string& raw, std::optional<int64_t> minval,
                                std::optional<int64_t> maxval) const {
    int64_t v;
    if (!py_int(raw, v)) fail("unable to parse " + raw);
    if (minval && v < *minval) fail(name + " must have minimum of " + py_int_repr(*minval));
    if (maxval && v > *maxval) fail(name + " must have maximum of " + py_int_repr(*maxval));
    return v;
}

double GCodeCommand::float_value(const std::string& name, const std::string& raw, std::optional<double> minval,
                                 std::optional<double> maxval, std::optional<double> above,
                                 std::optional<double> below) const {
    double v;
    if (!py_float(raw, v)) fail("unable to parse " + raw);
    if (minval && v < *minval) fail(name + " must have minimum of " + py_float_repr(*minval));
    if (maxval && v > *maxval) fail(name + " must have maximum of " + py_float_repr(*maxval));
    if (above && v <= *above) fail(name + " must be above " + py_float_repr(*above));
    if (below && v >= *below) fail(name + " must be below " + py_float_repr(*below));
    return v;
}

int64_t GCodeCommand::get_int(const std::string& name, std::optional<int64_t> minval,
                              std::optional<int64_t> maxval) const {
    return int_value(name, get(name), minval, maxval);
}

int64_t GCodeCommand::get_int_or(const std::string& name, int64_t dflt, std::optional<int64_t> minval,
                                 std::optional<int64_t> maxval) const {
    const std::string* v = params_.find(name);
    if (!v) return dflt;
    return int_value(name, *v, minval, maxval);
}

double GCodeCommand::get_float(const std::string& name, std::optional<double> minval,
                               std::optional<double> maxval, std::optional<double> above,
                               std::optional<double> below) const {
    return float_value(name, get(name), minval, maxval, above, below);
}

double GCodeCommand::get_float_or(const std::string& name, double dflt, std::optional<double> minval,
                                  std::optional<double> maxval, std::optional<double> above,
                                  std::optional<double> below) const {
    const std::string* v = params_.find(name);
    if (!v) return dflt;
    return float_value(name, *v, minval, maxval, above, below);
}

}  // namespace ph::gc
