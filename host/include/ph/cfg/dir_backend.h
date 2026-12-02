// SPDX-License-Identifier: GPL-3.0-only
// POSIX directory backend (PC only: its own library ph_cfg_pc, so the chip build never sees <dirent.h>).
#pragma once
#include "ph/cfg/vfs.h"

namespace ph::cfg {

// vpath /a/b is <host_root>/a/b. Symlinks are followed by the OS and not modelled. write_replace writes <path>.tmp, fsyncs, renames.
class DirBackend : public FileSource, public FileSink {
 public:
    explicit DirBackend(std::string host_root);
    NodeKind stat(std::string_view vpath) const override;
    bool list(std::string_view vdir, std::vector<std::string>& names) const override;
    int read(std::string_view vpath, std::string& out, size_t max) override;
    int write_replace(std::string_view vpath, std::string_view data) override;
    int copy(std::string_view from, std::string_view to) override;
    int rename(std::string_view from, std::string_view to) override;
    int remove(std::string_view vpath) override;

 private:
    std::string host(std::string_view vpath) const;
    std::string root_;
};

}  // namespace ph::cfg
