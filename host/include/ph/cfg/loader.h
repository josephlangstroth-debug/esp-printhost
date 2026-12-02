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

// Measurements of one load (plan Task 18, gate G8).
struct LoadStats {
    size_t peak_open_text_bytes = 0;  // the most text the include walker held at once: the sum over the open files of the include stack
    size_t files_read = 0;            // read attempts, the length of ConfigStore::files()
};

struct Loaded {
    std::shared_ptr<const ConfigStore> config;    // regular text, includes flattened, the autosave block merged in (source '*AUTOSAVE*', Origin::file kAutosaveFile)
    std::shared_ptr<const ConfigStore> autosave;  // the block alone (file 0 = the top file); always set, empty when there is no block
    bool autosave_found = false;                  // the block text of find_autosave_data is non-empty (true with no header and no corruption)
    std::vector<std::string> warnings;            // the autosave corruption strings
    LoadReport report;
    LoadStats stats;
};

enum ReadCode { kReadOk = 0, kReadOpenFailed = 1, kReadTooBig = 2 };

// configfile.py:148-157: strict UTF-8 (CPython `open(f, 'r')` under -X utf8), universal newlines (\r\n and lone \r become \n),
// then replace('\r\n', '\n') (a no-op after that). `data` is empty unless kReadOk.
int read_config_file(FileSource&, std::string_view vpath, const Limits&, std::string& data);

// configfile.py:187-232 for one top file. The top file is added to the store's files() first. False when any Error was added to
// `report` during the call. Explicit stack, no recursion.
bool build_fileconfig_with_includes(FileSource&, std::string_view data, std::string_view filename, ConfigStore&, LoadReport&, const Limits&,
                                    LoadStats* stats = nullptr);

// The same, taking the top text by move: the walker then holds the file once (no copy). Used by load_main_config.
bool build_fileconfig_with_includes_moved(FileSource&, std::string&& data, std::string_view filename, ConfigStore&, LoadReport&, const Limits&,
                                    LoadStats* stats = nullptr);

// configfile.py:301-313: the autosave block is split off first, strip_duplicates runs against the regular store, then the block is
// merged. A relative main_path is joined against "/".
Loaded load_main_config(FileSource&, std::string_view main_path, const LoadOptions& = {});

}  // namespace ph::cfg
