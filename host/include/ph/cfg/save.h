// SPDX-License-Identifier: GPL-3.0-only
// ConfigAutoSave of Klipper's configfile.py (set, remove_section, the pending status, cmd_SAVE_CONFIG up to the write) over a FileSource,
// plus the write itself (D10: the main file is only ever replaced by an atomic rename).
#pragma once
#include "ph/cfg/autosave.h"
#include "ph/cfg/diag.h"
#include "ph/cfg/limits.h"
#include "ph/cfg/store.h"
#include "ph/cfg/vfs.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ph::cfg {

struct PendingStatus {  // status_save_pending and save_config_pending (configfile.py:314-343); insertion order is data
    bool pending = false;
    // nullopt: the section was removed. The option keys are as given to set() (not lower-cased), like Klipper's dict.
    std::vector<std::pair<std::string, std::optional<std::vector<std::pair<std::string, std::string>>>>> items;
};

class Clock {
  public:
    virtual ~Clock() = default;
    virtual std::string stamp(FileSource& fs, std::string_view main_path) const = 0;  // "-YYYYmmdd_HHMMSS" or "-seq000123"
};
class FixedClock : public Clock {
  public:
    explicit FixedClock(std::string s) : s_(std::move(s)) {}
    std::string stamp(FileSource&, std::string_view) const override { return s_; }

  private:
    std::string s_;
};
// "-seq%06d": 1 + the highest N among the existing "<stem>-seqNNNNNN.cfg" (or "<name>-seqNNNNNN" when main_path does not end in
// ".cfg") in main_path's directory, 0 when none.
class SeqClock : public Clock {
  public:
    std::string stamp(FileSource& fs, std::string_view main_path) const override;
};

struct SavePlan {
    bool ok = false;
    bool noop = false;  // the autosave state has no sections (cmd_SAVE_CONFIG returns silently)
    Diag error;         // when !ok: klipper_text is the exact gcmd.error text (empty for a host-only refusal, then code is ph-*)
    std::string main_name, backup_name, temp_name, new_text;
};

// Codes of SavePlan::error: save.unreadable, save.corrupt, save.unparsable, save.conflict (Klipper's four texts), ph-limit-file and the
// limit codes of the include walker (host-only). ph-limit-file is also returned when the merged text would exceed limits.max_file_bytes.
class AutoSave {
  public:
    explicit AutoSave(const ConfigStore& loaded_autosave);  // copies the autosave store of Loaded
    // 0; -1 for section "DEFAULT" (Klipper: ValueError from add_section, an internal error); -2 when a store limit is hit (set() frees orphaned arena bytes itself, so repeated replacements never exhaust the arena); -3 when the
    // option name has a byte >= 0x80 (Python's lower() is not reproduced). Nothing changes on a nonzero result. `value` is str(value).
    int set(std::string_view section, std::string_view option, std::string value);
    void remove_section(std::string_view section);
    PendingStatus pending() const;
    // cmd_SAVE_CONFIG up to the write (configfile.py:352-394), in Klipper's order, reading main_path and its includes through `fs`
    SavePlan plan(std::string_view main_path, FileSource& fs, const Clock& clock, const Limits& limits) const;
    // D10: copy main to backup, write_replace temp, rename temp over main; 0 or the first nonzero FsErr (Klipper's text for it is
    // "Unable to write config file during SAVE_CONFIG"). kFsIo when the plan is not ok or a noop.
    int apply(const SavePlan&, FileSink&) const;
    const ConfigStore& state() const { return state_; }

  private:
    ConfigStore state_;
    PendingStatus pending_;
};

}  // namespace ph::cfg
