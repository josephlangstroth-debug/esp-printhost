// SPDX-License-Identifier: GPL-3.0-only
#include "ph/cfg/vfs.h"

#include "ph/cfg/path.h"

#include <algorithm>

namespace ph::cfg {

namespace {
// Absolute, lexically normalised key for the in-memory tree ('//x' is not special there).
std::string mem_key(std::string_view p) {
    std::string n = py_normpath(py_join("/", p));
    if (n.size() >= 2 && n[0] == '/' && n[1] == '/') n.erase(0, 1);
    return n;
}
std::string parent_of(const std::string& k) {
    size_t i = k.rfind('/');
    return i == 0 ? "/" : k.substr(0, i);
}
std::string leaf_of(const std::string& k) { return k.substr(k.rfind('/') + 1); }
}  // namespace

// ---- MemBackend ----

MemBackend::MemBackend() { dirs_.insert("/"); }

void MemBackend::mkdir(std::string_view vpath) {
    std::string k = mem_key(vpath);
    while (true) {
        dirs_.insert(k);
        if (k == "/") break;
        k = parent_of(k);
    }
}

void MemBackend::put(std::string_view vpath, std::string data) {
    std::string k = mem_key(vpath);
    mkdir(parent_of(k));
    files_[k] = std::move(data);
}

NodeKind MemBackend::stat(std::string_view vpath) const {
    std::string k = mem_key(vpath);
    if (files_.count(k)) return NodeKind::File;
    if (dirs_.count(k)) return NodeKind::Dir;
    return NodeKind::None;
}

bool MemBackend::list(std::string_view vdir, std::vector<std::string>& names) const {
    std::string k = mem_key(vdir);
    names.clear();
    if (!dirs_.count(k)) return false;
    for (const auto& f : files_)
        if (f.first != "/" && parent_of(f.first) == k) names.push_back(leaf_of(f.first));
    for (const auto& d : dirs_)
        if (d != "/" && parent_of(d) == k) names.push_back(leaf_of(d));
    return true;
}

int MemBackend::read(std::string_view vpath, std::string& out, size_t max) {
    out.clear();
    std::string k = mem_key(vpath);
    auto it = files_.find(k);
    if (it == files_.end()) return dirs_.count(k) ? kFsIsDir : kFsNotFound;
    if (it->second.size() > max) return kFsTooBig;
    out = it->second;
    return kFsOk;
}

int MemBackend::write_replace(std::string_view vpath, std::string_view data) {
    std::string k = mem_key(vpath);
    if (dirs_.count(k)) return kFsIsDir;
    if (!dirs_.count(parent_of(k))) return kFsNotFound;
    files_[k] = std::string(data);
    return kFsOk;
}

int MemBackend::copy(std::string_view from, std::string_view to) {
    std::string f = mem_key(from);
    auto it = files_.find(f);
    if (it == files_.end()) return dirs_.count(f) ? kFsIsDir : kFsNotFound;
    std::string data = it->second;
    return write_replace(to, data);
}

int MemBackend::rename(std::string_view from, std::string_view to) {
    std::string f = mem_key(from), t = mem_key(to);
    auto it = files_.find(f);
    if (it == files_.end()) return dirs_.count(f) ? kFsIsDir : kFsNotFound;
    if (dirs_.count(t)) return kFsIsDir;
    if (!dirs_.count(parent_of(t))) return kFsNotFound;
    std::string data = std::move(it->second);
    files_.erase(it);
    files_[t] = std::move(data);
    return kFsOk;
}

int MemBackend::remove(std::string_view vpath) {
    std::string k = mem_key(vpath);
    if (files_.erase(k)) return kFsOk;
    return dirs_.count(k) ? kFsIsDir : kFsNotFound;
}

// ---- Vfs ----

void Vfs::mount(std::string_view prefix, FileSource* src, FileSink* sink) {
    std::string p = py_normpath(py_join("/", prefix));
    if (p.size() >= 2 && p[0] == '/' && p[1] == '/') p.erase(0, 1);
    for (auto& m : mounts_)
        if (m.prefix == p) {
            m.src = src;
            m.sink = sink;
            return;
        }
    mounts_.push_back({p, src, sink});
}

int Vfs::find_mount(const std::string& p) const {
    int best = -1;
    size_t best_len = 0;
    for (size_t i = 0; i < mounts_.size(); ++i) {
        const std::string& m = mounts_[i].prefix;
        bool hit = m == "/" || p == m || (p.size() > m.size() && p.compare(0, m.size(), m) == 0 && p[m.size()] == '/');
        if (hit && (best < 0 || m.size() > best_len)) {
            best = static_cast<int>(i);
            best_len = m.size();
        }
    }
    return best;
}

std::string Vfs::below(const Mount& m, const std::string& p) {
    if (m.prefix == "/") return p;
    if (p == m.prefix) return "/";
    return p.substr(m.prefix.size());
}

bool Vfs::is_mount_or_ancestor(const std::string& p) const {
    for (const auto& m : mounts_) {
        if (m.prefix == p) return true;
        if (p == "/" || (m.prefix.size() > p.size() && m.prefix.compare(0, p.size(), p) == 0 && m.prefix[p.size()] == '/')) return true;
    }
    return false;
}

NodeKind Vfs::stat_norm(const std::string& p) const {
    if (is_mount_or_ancestor(p)) return NodeKind::Dir;
    int mi = find_mount(p);
    if (mi < 0) return NodeKind::None;
    return mounts_[mi].src->stat(below(mounts_[mi], p));
}

// P6: '..' is resolved physically. The directory being left must exist as a directory; so must the directory a '.' component is applied to.
Vfs::Resolved Vfs::resolve(std::string_view vpath) const {
    Resolved r;
    if (vpath.empty() || vpath[0] != '/') return r;
    std::vector<std::string> comps;
    std::string cur = "/";
    size_t i = 0;
    while (i <= vpath.size()) {
        size_t j = vpath.find('/', i);
        if (j == std::string_view::npos) j = vpath.size();
        std::string_view c = vpath.substr(i, j - i);
        i = j + 1;
        if (c.empty()) continue;
        if (c == ".") {  // like "..": the directory being "left" must be one (POSIX: "file/." is ENOTDIR)
            if (stat_norm(cur) != NodeKind::Dir) return r;
            continue;
        }
        if (c == "..") {
            if (stat_norm(cur) != NodeKind::Dir) return r;
            if (!comps.empty()) comps.pop_back();
        } else {
            comps.emplace_back(c);
        }
        cur = "/";
        for (size_t k = 0; k < comps.size(); ++k) {
            if (k) cur += '/';
            cur += comps[k];
        }
    }
    r.ok = true;
    r.path = cur;
    return r;
}

NodeKind Vfs::stat(std::string_view vpath) const {
    Resolved r = resolve(vpath);
    return r.ok ? stat_norm(r.path) : NodeKind::None;
}

bool Vfs::list(std::string_view vdir, std::vector<std::string>& names) const {
    names.clear();
    Resolved r = resolve(vdir);
    if (!r.ok) return false;
    const std::string& d = r.path;
    bool special = is_mount_or_ancestor(d);
    int mi = find_mount(d);
    std::vector<std::string> out;
    bool got = false;
    if (mi >= 0) got = mounts_[mi].src->list(below(mounts_[mi], d), out);
    if (!got && !special) return false;
    if (!got) out.clear();
    for (const auto& m : mounts_) {
        if (m.prefix == "/" || m.prefix == d) continue;
        std::string pre = d == "/" ? "/" : d + "/";
        if (m.prefix.size() > pre.size() && m.prefix.compare(0, pre.size(), pre) == 0) {
            size_t e = m.prefix.find('/', pre.size());
            out.push_back(m.prefix.substr(pre.size(), e == std::string::npos ? std::string::npos : e - pre.size()));
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    names = std::move(out);
    return true;
}

int Vfs::read(std::string_view vpath, std::string& out, size_t max) {
    out.clear();
    Resolved r = resolve(vpath);
    if (!r.ok) return kFsNotFound;
    if (is_mount_or_ancestor(r.path)) return kFsIsDir;
    int mi = find_mount(r.path);
    if (mi < 0) return kFsNotFound;
    return mounts_[mi].src->read(below(mounts_[mi], r.path), out, max);
}

int Vfs::write_replace(std::string_view vpath, std::string_view data) {
    Resolved r = resolve(vpath);
    if (!r.ok) return kFsNotFound;
    if (is_mount_or_ancestor(r.path)) return kFsIsDir;
    int mi = find_mount(r.path);
    if (mi < 0) return kFsNotFound;
    if (!mounts_[mi].sink) return kFsIo;
    return mounts_[mi].sink->write_replace(below(mounts_[mi], r.path), data);
}

int Vfs::copy(std::string_view from, std::string_view to) {
    Resolved a = resolve(from), b = resolve(to);
    if (!a.ok || !b.ok) return kFsNotFound;
    if (is_mount_or_ancestor(a.path) || is_mount_or_ancestor(b.path)) return kFsIsDir;
    int ma = find_mount(a.path), mb = find_mount(b.path);
    if (ma < 0 || mb < 0) return kFsNotFound;
    if (ma != mb || !mounts_[ma].sink) return kFsIo;  // across two mounts the copy would not be atomic
    return mounts_[ma].sink->copy(below(mounts_[ma], a.path), below(mounts_[mb], b.path));
}

int Vfs::rename(std::string_view from, std::string_view to) {
    Resolved a = resolve(from), b = resolve(to);
    if (!a.ok || !b.ok) return kFsNotFound;
    if (is_mount_or_ancestor(a.path) || is_mount_or_ancestor(b.path)) return kFsIsDir;
    int ma = find_mount(a.path), mb = find_mount(b.path);
    if (ma < 0 || mb < 0) return kFsNotFound;
    if (ma != mb || !mounts_[ma].sink) return kFsIo;
    return mounts_[ma].sink->rename(below(mounts_[ma], a.path), below(mounts_[mb], b.path));
}

int Vfs::remove(std::string_view vpath) {
    Resolved r = resolve(vpath);
    if (!r.ok) return kFsNotFound;
    if (is_mount_or_ancestor(r.path)) return kFsIsDir;
    int mi = find_mount(r.path);
    if (mi < 0) return kFsNotFound;
    if (!mounts_[mi].sink) return kFsIo;
    return mounts_[mi].sink->remove(below(mounts_[mi], r.path));
}

}  // namespace ph::cfg
