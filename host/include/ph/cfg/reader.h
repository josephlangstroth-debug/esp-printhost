// SPDX-License-Identifier: GPL-3.0-only
// The configparser core of Klipper's reader: configparser.RawConfigParser._read (CPython 3.12.3) for one buffer, and
// ConfigFileReader.append_fileconfig (configfile.py:162-175). Result codes, no exceptions.
#pragma once
#include "ph/cfg/limits.h"
#include "ph/cfg/store.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ph::cfg {

struct ParserProfile {
    bool inline_prefixes = true;  // Klipper: inline_comment_prefixes=(';', '#'); configparser.ConfigParser(): none
    // configparser strict=True: a section header seen twice in one buffer and an option seen twice in one section of one buffer
    // stop the read at once with DuplicateSection / DuplicateOption (a pending ParsingError is dropped, as Python raises instead).
    // [DEFAULT] may be repeated; its options may not. Klipper's own parser is not strict (the default).
    bool strict = false;
};
struct HostIssue {
    std::string code;  // "ph-nonascii-name", "ph-limit-line", "ph-limit-sections", ...
    Origin where;
    std::string text;
    size_t count = 1;  // how many issues this entry stands for: > 1 only for the closing summary of a capped code ("N more ... not listed")
};
struct ReadStatus {
    enum Code { Ok, ParsingError, MissingSectionHeader, DuplicateSection, DuplicateOption } code = Ok;
    std::string text;             // Python's str(e); empty when Ok (not reproduced for the two duplicate codes: `loadVariables` replaces it)
    bool inexact = false;         // the text contains a repr of non-ASCII
    std::vector<HostIssue> host;  // refusals of the host; parsing went on after each. ph-nonascii-name and ph-limit-line: at most 16 listed per buffer + a summary
};

class ParserCore {  // configparser.RawConfigParser._read, CPython 3.12.3
  public:
    ParserCore(ConfigStore&, const Limits&, ParserProfile = {});
    // read_file(StringIO(text), source) for ONE buffer; state (current section, open option, indent) starts empty and ends with the call.
    // `first_line` is the true line number of the buffer's first line (diagnostics and origins only).
    ReadStatus read(std::string_view text, std::string_view source, uint16_t file, uint32_t first_line);

  private:
    ConfigStore& store_;
    Limits lim_;
    ParserProfile prof_;
};

// append_fileconfig: empty data returns Ok; every line is cut at its first '#'; then ParserCore::read.
ReadStatus append_fileconfig(ConfigStore&, const Limits&, std::string_view data, std::string_view source, uint16_t file, uint32_t first_line);

}  // namespace ph::cfg
