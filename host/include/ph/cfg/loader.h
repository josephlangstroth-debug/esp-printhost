// SPDX-License-Identifier: GPL-3.0-only
// The file reader and include walker of Klipper's configfile.py (ConfigFileReader.read_config_file, _resolve_include,
// _parse_config, build_fileconfig_with_includes), with collect-all error handling (plan decision 10).
#pragma once
#include "ph/cfg/diag.h"
#include "ph/cfg/limits.h"
#include "ph/cfg/store.h"
#include "ph/cfg/vfs.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ph::cfg {

struct LoadOptions {
    Limits limits;
};

struct Loaded {
    std::shared_ptr<const ConfigStore> config;    // regular text, includes flattened (Task 9 appends the autosave to it)
    std::shared_ptr<const ConfigStore> autosave;  // null until Task 9
    std::string top_text;                         // top file as read_config_file returns it
    std::vector<std::string> warnings;            // the autosave corruption strings (Task 9)
    LoadReport report;
};

enum ReadCode { kReadOk = 0, kReadOpenFailed = 1, kReadTooBig = 2 };

// configfile.py:148-157: strict UTF-8 (CPython `open(f, 'r')` under -X utf8), universal newlines (\r\n and lone \r become \n),
// then replace('\r\n', '\n') (a no-op after that). `data` is empty unless kReadOk.
int read_config_file(FileSource&, std::string_view vpath, const Limits&, std::string& data);

// configfile.py:187-232 for one top file. The top file is added to the store's files() first. False when any Error was added to
// `report` during the call. Explicit stack, no recursion.
bool build_fileconfig_with_includes(FileSource&, std::string_view data, std::string_view filename, ConfigStore&, LoadReport&, const Limits&);

// Here the whole top text is regular text (Task 9 splits the autosave block off first). A relative main_path is joined against "/".
Loaded load_main_config(FileSource&, std::string_view main_path, const LoadOptions& = {});

}  // namespace ph::cfg
