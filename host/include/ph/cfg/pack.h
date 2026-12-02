// SPDX-License-Identifier: GPL-3.0-only
// RPK1: the read-only image of the RatOS configuration tree in a flash slot (design 12.2, plan decision 5, tools/ratos_pack.py writes it).
// All integers little-endian. Header (128 bytes at offset 0): "RPK1", u16 version = 1, u16 header_len = 128, u32 seq, u32 file_count,
// u32 index_off = 128, u32 index_len, u32 data_off, u32 data_len, u8[20] tree_commit, u8[20] configurator_commit, u8[32] sha256 of
// [index_off, data_off + data_len), u32 flags = 0, u8[16] reserved, u32 crc32 of bytes 0..123. Index: file_count entries of 20 bytes
// {path_off (from index_off), path_len, data_off (from header.data_off), data_len, crc32 of the file}, strictly ascending by path bytes,
// then the path table; data: the files back to back, each padded to 4.
#pragma once
#include "ph/cfg/vfs.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ph::cfg {

struct PackReader {
    bool (*read)(void* ctx, uint32_t off, void* buf, uint32_t len);  // false on a failed or out-of-range read
    void* ctx;
};

struct PackInfo {
    uint32_t seq = 0, file_count = 0;
    uint8_t tree_commit[20] = {}, configurator_commit[20] = {}, sha256[32] = {};
};

enum PackErr : int { kPackOk = 0, kPackMagic = -1, kPackVersion = -2, kPackHeader = -3, kPackCrc = -4, kPackRanges = -5, kPackIndex = -6 };

// Read only; the paths below the mount point start with '/', stored paths have none. The index is copied into the object at open().
class PackBackend : public FileSource {
 public:
    PackBackend() = default;
    // Checks, in this order: header readable and slot_size >= 128 (else -3), magic (-1), version (-2), header_len == 128 (-3), header
    // CRC (-4); then index_off == 128, index_len a multiple of 4 and >= file_count * 20, data_off == index_off + index_len, data_len a
    // multiple of 4, the whole image inside slot_size (-5); then the index is read and every entry checked: path inside the path table,
    // non-empty, no NUL, no leading slash, file range inside data_len, strictly ascending paths (-6). Does not check SHA-256 (update time
    // only) nor the files' CRCs (checked per read).
    static int open(const PackReader&, uint32_t slot_size, PackBackend& out, PackInfo* info = nullptr);
    NodeKind stat(std::string_view vpath) const override;  // "/" is a Dir; a Dir when some path starts with "<p>/"; a trailing slash is no path
    bool list(std::string_view vdir, std::vector<std::string>& names) const override;  // first components, ascending, no duplicates
    int read(std::string_view vpath, std::string& out, size_t max) override;  // kFsIo when a read fails or the CRC differs

 private:
    struct Entry {
        uint32_t path_off, path_len, data_off, data_len, crc;
    };
    Entry entry(size_t i) const;
    std::string_view path_of(const Entry& e) const;
    size_t lower_bound(std::string_view p) const;  // first entry whose path is >= p
    PackReader rd_{nullptr, nullptr};
    uint32_t data_base_ = 0;  // absolute offset of the data area
    uint32_t count_ = 0;
    std::string index_;  // index and path table
};

// A/B choice: the valid slot with the higher seq; equal seq prefers A. Returns 0 when A was chosen, 1 when B, -1 when neither opens; `out` is the chosen one.
int pick_slot(const PackReader& a, uint32_t size_a, const PackReader& b, uint32_t size_b, PackBackend& out);

}  // namespace ph::cfg
