// SPDX-License-Identifier: GPL-3.0-only
#include "ph/cfg/pack.h"

#include "ph/cfg/crc32.h"

#include <algorithm>
#include <cstring>

namespace ph::cfg {

namespace {
constexpr uint32_t kHeaderLen = 128;
constexpr uint32_t kEntryLen = 20;

uint16_t le16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t le32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
bool starts_with(std::string_view s, std::string_view prefix) { return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0; }
}  // namespace

int PackBackend::open(const PackReader& rd, uint32_t slot_size, PackBackend& out, PackInfo* info) {
    uint8_t h[kHeaderLen];
    if (!rd.read || slot_size < kHeaderLen || !rd.read(rd.ctx, 0, h, kHeaderLen)) return kPackHeader;
    if (std::memcmp(h, "RPK1", 4) != 0) return kPackMagic;
    if (le16(h + 4) != 1) return kPackVersion;
    if (le16(h + 6) != kHeaderLen) return kPackHeader;
    if (crc32_update(0, h, 124) != le32(h + 124)) return kPackCrc;
    const uint32_t seq = le32(h + 8), count = le32(h + 12), index_off = le32(h + 16), index_len = le32(h + 20), data_off = le32(h + 24),
                   data_len = le32(h + 28);
    if (index_off != kHeaderLen) return kPackRanges;
    if (static_cast<uint64_t>(count) * kEntryLen > index_len || index_len % 4 != 0) return kPackRanges;
    if (static_cast<uint64_t>(index_off) + index_len != data_off || data_len % 4 != 0) return kPackRanges;
    if (static_cast<uint64_t>(data_off) + data_len > slot_size) return kPackRanges;

    PackBackend tmp;
    tmp.rd_ = rd;
    tmp.data_base_ = data_off;
    tmp.count_ = count;
    tmp.index_.assign(index_len, '\0');
    if (index_len && !rd.read(rd.ctx, index_off, &tmp.index_[0], index_len)) return kPackIndex;
    const uint64_t table_start = static_cast<uint64_t>(count) * kEntryLen;
    std::string_view last;
    for (uint32_t i = 0; i < count; ++i) {
        const Entry e = tmp.entry(i);
        if (e.path_len == 0 || e.path_off < table_start || static_cast<uint64_t>(e.path_off) + e.path_len > index_len) return kPackIndex;
        if (static_cast<uint64_t>(e.data_off) + e.data_len > data_len) return kPackIndex;
        const std::string_view p = tmp.path_of(e);
        if (p[0] == '/' || p.find('\0') != std::string_view::npos) return kPackIndex;
        if (i > 0 && !(last < p)) return kPackIndex;  // strictly ascending by bytes
        last = p;
    }
    if (info) {
        info->seq = seq;
        info->file_count = count;
        std::memcpy(info->tree_commit, h + 32, 20);
        std::memcpy(info->configurator_commit, h + 52, 20);
        std::memcpy(info->sha256, h + 72, 32);
    }
    out = std::move(tmp);
    return kPackOk;
}

PackBackend::Entry PackBackend::entry(size_t i) const {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(index_.data()) + i * kEntryLen;
    return Entry{le32(p), le32(p + 4), le32(p + 8), le32(p + 12), le32(p + 16)};
}

std::string_view PackBackend::path_of(const Entry& e) const { return std::string_view(index_).substr(e.path_off, e.path_len); }

size_t PackBackend::lower_bound(std::string_view p) const {
    size_t lo = 0, hi = count_;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (path_of(entry(mid)) < p) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

NodeKind PackBackend::stat(std::string_view vpath) const {
    if (vpath == "/") return NodeKind::Dir;
    if (vpath.size() < 2 || vpath[0] != '/' || vpath.back() == '/') return NodeKind::None;
    const std::string_view p = vpath.substr(1);
    size_t i = lower_bound(p);
    if (i < count_ && path_of(entry(i)) == p) return NodeKind::File;
    std::string prefix(p);
    prefix += '/';
    i = lower_bound(prefix);
    if (i < count_ && starts_with(path_of(entry(i)), prefix)) return NodeKind::Dir;
    return NodeKind::None;
}

bool PackBackend::list(std::string_view vdir, std::vector<std::string>& names) const {
    names.clear();
    if (stat(vdir) != NodeKind::Dir) return false;
    std::string prefix = vdir == "/" ? std::string() : std::string(vdir.substr(1)) + "/";
    for (size_t i = lower_bound(prefix); i < count_; ++i) {
        const std::string_view p = path_of(entry(i));
        if (!starts_with(p, prefix)) break;
        std::string_view rest = p.substr(prefix.size());
        rest = rest.substr(0, rest.find('/'));
        if (names.empty() || names.back() != rest) names.emplace_back(rest);
    }
    return true;
}

int PackBackend::read(std::string_view vpath, std::string& out, size_t max) {
    out.clear();
    const NodeKind k = stat(vpath);
    if (k == NodeKind::Dir) return kFsIsDir;
    if (k == NodeKind::None) return kFsNotFound;
    const Entry e = entry(lower_bound(vpath.substr(1)));
    if (e.data_len > max) return kFsTooBig;
    out.assign(e.data_len, '\0');
    if (e.data_len && !rd_.read(rd_.ctx, data_base_ + e.data_off, &out[0], e.data_len)) {
        out.clear();
        return kFsIo;
    }
    if (crc32_update(0, out.data(), out.size()) != e.crc) {
        out.clear();
        return kFsIo;
    }
    return kFsOk;
}

int pick_slot(const PackReader& a, uint32_t size_a, const PackReader& b, uint32_t size_b, PackBackend& out) {
    PackBackend pa, pb;
    PackInfo ia, ib;
    const bool ok_a = PackBackend::open(a, size_a, pa, &ia) == kPackOk;
    const bool ok_b = PackBackend::open(b, size_b, pb, &ib) == kPackOk;
    if (!ok_a && !ok_b) return -1;
    if (ok_a && (!ok_b || ia.seq >= ib.seq)) {
        out = std::move(pa);
        return 0;
    }
    out = std::move(pb);
    return 1;
}

}  // namespace ph::cfg
