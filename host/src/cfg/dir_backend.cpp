// SPDX-License-Identifier: GPL-3.0-only
#include "ph/cfg/dir_backend.h"

#include "ph/cfg/path.h"

#include <cerrno>
#include <cstdio>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ph::cfg {

namespace {
int map_errno(int e) {
    if (e == ENOENT || e == ENOTDIR) return kFsNotFound;
    if (e == EISDIR) return kFsIsDir;
    return kFsIo;
}
}  // namespace

DirBackend::DirBackend(std::string host_root) : root_(std::move(host_root)) {
    while (root_.size() > 1 && root_.back() == '/') root_.pop_back();
}

std::string DirBackend::host(std::string_view vpath) const {
    // normalised lexically first, so a '..' can never leave the root
    std::string n = py_normpath(py_join("/", vpath));
    if (n.size() >= 2 && n[0] == '/' && n[1] == '/') n.erase(0, 1);
    if (n == "/") return root_.empty() ? "/" : root_;
    return root_ + n;
}

NodeKind DirBackend::stat(std::string_view vpath) const {
    struct ::stat st;
    if (::stat(host(vpath).c_str(), &st) != 0) return NodeKind::None;
    if (S_ISREG(st.st_mode)) return NodeKind::File;
    if (S_ISDIR(st.st_mode)) return NodeKind::Dir;
    return NodeKind::None;
}

bool DirBackend::list(std::string_view vdir, std::vector<std::string>& names) const {
    names.clear();
    DIR* d = ::opendir(host(vdir).c_str());
    if (!d) return false;
    while (struct dirent* e = ::readdir(d)) {
        std::string n = e->d_name;
        if (n == "." || n == "..") continue;
        names.push_back(n);
    }
    ::closedir(d);
    return true;
}

int DirBackend::read(std::string_view vpath, std::string& out, size_t max) {
    out.clear();
    std::string h = host(vpath);
    struct ::stat st;
    if (::stat(h.c_str(), &st) != 0) return map_errno(errno);
    if (S_ISDIR(st.st_mode)) return kFsIsDir;
    if (!S_ISREG(st.st_mode)) return kFsNotFound;
    if (static_cast<unsigned long long>(st.st_size) > max) return kFsTooBig;
    int fd = ::open(h.c_str(), O_RDONLY);
    if (fd < 0) return map_errno(errno);
    char buf[16384];
    int rc = kFsOk;
    while (true) {
        ssize_t n = ::read(fd, buf, sizeof buf);
        if (n < 0) {
            if (errno == EINTR) continue;
            rc = kFsIo;
            break;
        }
        if (n == 0) break;
        if (out.size() + static_cast<size_t>(n) > max) {
            rc = kFsTooBig;
            break;
        }
        out.append(buf, static_cast<size_t>(n));
    }
    ::close(fd);
    if (rc != kFsOk) out.clear();
    return rc;
}

int DirBackend::write_replace(std::string_view vpath, std::string_view data) {
    std::string h = host(vpath);
    NodeKind k = stat(vpath);
    if (k == NodeKind::Dir) return kFsIsDir;
    std::string tmp = h + ".tmp";
    int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return map_errno(errno);
    size_t off = 0;
    int rc = kFsOk;
    while (off < data.size()) {
        ssize_t n = ::write(fd, data.data() + off, data.size() - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            rc = kFsIo;
            break;
        }
        off += static_cast<size_t>(n);
    }
    if (rc == kFsOk && ::fsync(fd) != 0) rc = kFsIo;
    if (::close(fd) != 0 && rc == kFsOk) rc = kFsIo;
    if (rc == kFsOk && ::rename(tmp.c_str(), h.c_str()) != 0) rc = map_errno(errno);
    if (rc != kFsOk) ::unlink(tmp.c_str());
    return rc;
}

int DirBackend::copy(std::string_view from, std::string_view to) {
    std::string data;
    int rc = read(from, data, static_cast<size_t>(-1));
    if (rc != kFsOk) return rc;
    return write_replace(to, data);
}

int DirBackend::rename(std::string_view from, std::string_view to) {
    NodeKind k = stat(from);
    if (k == NodeKind::None) return kFsNotFound;
    if (k == NodeKind::Dir || stat(to) == NodeKind::Dir) return kFsIsDir;
    if (::rename(host(from).c_str(), host(to).c_str()) != 0) return map_errno(errno);
    return kFsOk;
}

int DirBackend::remove(std::string_view vpath) {
    NodeKind k = stat(vpath);
    if (k == NodeKind::None) return kFsNotFound;
    if (k == NodeKind::Dir) return kFsIsDir;
    if (::unlink(host(vpath).c_str()) != 0) return map_errno(errno);
    return kFsOk;
}

}  // namespace ph::cfg
