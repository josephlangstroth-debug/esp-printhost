// SPDX-License-Identifier: GPL-3.0-only
// Port of ConfigAutoSave._find_autosave_data and _strip_duplicates (klippy/configfile.py:254-300 at the pin).
#include "ph/cfg/autosave.h"

#include "ph/cfg/pyrules.h"

#include <vector>

namespace ph::cfg {

const char* const kAutosaveWarningText[3] = {
    "",
    "Can't read autosave from config file - autosave state corrupted",
    "Can't read autosave from config file - modifications after header",
};

AutosaveSplit find_autosave_data(std::string_view data) {
    AutosaveSplit out;
    std::string_view regular = data;
    std::string_view autosave;
    size_t pos = data.find(kAutosaveHeader);
    if (pos != std::string_view::npos) {
        regular = data.substr(0, pos);
        autosave = py_strip(data.substr(pos + kAutosaveHeader.size()));
    }
    if (regular.find("\n#*# ") != std::string_view::npos || autosave.find(kAutosaveHeader) != std::string_view::npos) {
        out.regular.assign(data);
        out.warning = 1;
        return out;
    }
    std::string joined;  // "\n".join([""] + [line[4:] ...] + [""])
    size_t i = 0;
    for (;;) {
        size_t nl = autosave.find('\n', i);
        std::string_view line = nl == std::string_view::npos ? autosave.substr(i) : autosave.substr(i, nl - i);
        const bool starts3 = line.substr(0, 3) == "#*#";
        const bool starts4 = line.substr(0, 4) == "#*# ";
        if ((!starts3 || (line.size() >= 4 && !starts4)) && !autosave.empty()) {
            out.regular.assign(data);
            out.warning = 2;
            return out;
        }
        joined += '\n';
        // line[4:]: the four leading characters of a prefixed line are ASCII, so bytes are code points here
        if (line.size() > 4) joined.append(line.substr(4));
        if (nl == std::string_view::npos) break;
        i = nl + 1;
    }
    joined += '\n';
    out.regular.assign(regular);
    out.autosave = std::move(joined);
    return out;
}

namespace {
// The last code point of a valid UTF-8 string starts after the last non-continuation byte.
size_t last_cp_start(std::string_view s) {
    size_t i = s.size();
    while (i > 0) {
        --i;
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) break;
    }
    return i;
}
}  // namespace

std::string strip_duplicates(std::string_view data, const ConfigStore& fileconfig) {
    std::vector<std::string> lines;
    size_t i = 0;
    for (;;) {
        size_t nl = data.find('\n', i);
        if (nl == std::string_view::npos) {
            lines.emplace_back(data.substr(i));
            break;
        }
        lines.emplace_back(data.substr(i, nl - i));
        i = nl + 1;
    }
    std::string section;  // None and '' both test [DEFAULT] only (RawConfigParser.has_option)
    bool is_dup_field = false;
    for (std::string& line : lines) {
        std::string_view pruned = line;
        size_t cut = pruned.find_first_of("#;");  // comment_r = [#;].*$
        if (cut != std::string_view::npos) pruned = pruned.substr(0, cut);
        pruned = py_rstrip(pruned);
        if (pruned.empty()) continue;
        char32_t cp = 0;
        utf8_decode(pruned, 0, cp);
        if (is_py_space(cp)) {
            if (is_dup_field) line.insert(line.begin(), '#');
            continue;
        }
        is_dup_field = false;
        if (pruned[0] == '[') {
            std::string_view inner = pruned.substr(1);  // pruned_line[1:-1]: drop the '[' and the last code point
            if (!inner.empty()) inner = inner.substr(0, last_cp_start(inner));
            section.assign(py_strip(inner));
            continue;
        }
        size_t f = 0;  // value_r = [^A-Za-z0-9_].*$ cuts at the first byte outside the set
        while (f < pruned.size()) {
            unsigned char c = static_cast<unsigned char>(pruned[f]);
            if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) break;
            ++f;
        }
        if (fileconfig.has_option(section, pruned.substr(0, f))) {
            is_dup_field = true;
            line.insert(line.begin(), '#');
        }
    }
    std::string out;
    for (size_t k = 0; k < lines.size(); ++k) {
        if (k) out += '\n';
        out += lines[k];
    }
    return out;
}

}  // namespace ph::cfg
