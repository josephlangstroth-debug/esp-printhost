// SPDX-License-Identifier: GPL-3.0-only
// The file system seam of the configuration loader (design 5.1; plan P6: '..' is resolved physically).
#pragma once
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace ph::cfg {

enum class NodeKind { None, File, Dir };
enum FsErr : int { kFsOk = 0, kFsNotFound = -1, kFsIsDir = -2, kFsTooBig = -3, kFsIo = -4, kFsExists = -5 };

class FileSource {
 public:
    virtual ~FileSource() = default;
    virtual NodeKind stat(std::string_view vpath) const = 0;
    virtual bool list(std::string_view vdir, std::vector<std::string>& names) const = 0;  // names only, any order; false if not a directory
    virtual int read(std::string_view vpath, std::string& out, size_t max) = 0;           // kFsOk; kFsNotFound; kFsIsDir; kFsTooBig (out empty, never partial)
};

class FileSink {  // atomic by contract
 public:
    virtual ~FileSink() = default;
    virtual int write_replace(std::string_view vpath, std::string_view data) = 0;
    virtual int copy(std::string_view from, std::string_view to) = 0;
    virtual int rename(std::string_view from, std::string_view to) = 0;  // replaces
    virtual int remove(std::string_view vpath) = 0;
};

// In-memory tree; paths absolute, normalised lexically on entry, relative to the mount. The parent directory of a written file must exist.
class MemBackend : public FileSource, public FileSink {
 public:
    MemBackend();
    void put(std::string_view vpath, std::string data);  // creates the parent directories
    void mkdir(std::string_view vpath);                  // creates the parents too
    NodeKind stat(std::string_view vpath) const override;
    bool list(std::string_view vdir, std::vector<std::string>& names) const override;
    int read(std::string_view vpath, std::string& out, size_t max) override;
    int write_replace(std::string_view vpath, std::string_view data) override;
    int copy(std::string_view from, std::string_view to) override;
    int rename(std::string_view from, std::string_view to) override;
    int remove(std::string_view vpath) override;

 private:
    std::map<std::string, std::string> files_;
    std::set<std::string> dirs_;
};

// Mount table. The backend sees the path below the prefix, starting with '/'.
class Vfs : public FileSource, public FileSink {
 public:
    void mount(std::string_view prefix, FileSource* src, FileSink* sink = nullptr);  // longest prefix wins
    NodeKind stat(std::string_view vpath) const override;
    bool list(std::string_view vdir, std::vector<std::string>& names) const override;
    int read(std::string_view vpath, std::string& out, size_t max) override;
    int write_replace(std::string_view vpath, std::string_view data) override;
    int copy(std::string_view from, std::string_view to) override;
    int rename(std::string_view from, std::string_view to) override;
    int remove(std::string_view vpath) override;

 private:
    struct Mount {
        std::string prefix;  // normalised, absolute
        FileSource* src;
        FileSink* sink;
    };
    struct Resolved {
        bool ok = false;
        std::string path;  // absolute, no '.', '..' or empty components
    };
    Resolved resolve(std::string_view vpath) const;
    NodeKind stat_norm(const std::string& p) const;
    bool is_mount_or_ancestor(const std::string& p) const;
    int find_mount(const std::string& p) const;  // index of the longest prefix, -1 if none
    static std::string below(const Mount& m, const std::string& p);
    std::vector<Mount> mounts_;
};

}  // namespace ph::cfg
