// SPDX-License-Identifier: GPL-3.0-only
#include "pack_writer.h"

#include "sha256.h"

#include "ph/cfg/crc32.h"
#include "ph/cfg/pyrules.h"

#include <algorithm>
#include <cstring>
#include <set>
#include <stdexcept>

namespace cfgt {

using namespace ph::cfg;

namespace {
void put16(std::string& s, uint32_t v) {
    s += static_cast<char>(v & 0xFF);
    s += static_cast<char>((v >> 8) & 0xFF);
}
void put32(std::string& s, uint32_t v) {
    for (int i = 0; i < 4; ++i) s += static_cast<char>((v >> (8 * i)) & 0xFF);
}
size_t pad4(size_t n) { return (n + 3) & ~static_cast<size_t>(3); }

std::string universal_newlines(const std::string& s) {
    std::string r;
    r.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\r') {
            r += '\n';
            if (i + 1 < s.size() && s[i + 1] == '\n') ++i;
        } else {
            r += s[i];
        }
    }
    return r;
}
}  // namespace

std::string pack_build(const std::vector<std::pair<std::string, std::string>>& files, uint32_t seq, const uint8_t tree[20], const uint8_t cfgr[20],
                       bool normalize) {
    std::vector<std::pair<std::string, std::string>> items;
    for (const auto& f : files) {
        const std::string& p = f.first;
        bool bad = p.empty() || p.front() == '/' || p.back() == '/' || p.find('\0') != std::string::npos || p.find("//") != std::string::npos;
        size_t a = 0;
        while (!bad && a <= p.size()) {
            size_t b = p.find('/', a);
            if (b == std::string::npos) b = p.size();
            const std::string comp = p.substr(a, b - a);
            if (comp == "." || comp == "..") bad = true;
            a = b + 1;
        }
        if (bad) throw std::invalid_argument(p + ": bad path");
        std::string data = f.second;
        if (normalize) {
            if (!utf8_valid(data)) throw std::invalid_argument(p + ": invalid UTF-8");
            data = universal_newlines(data);
        }
        items.emplace_back(p, std::move(data));
    }
    std::sort(items.begin(), items.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    std::set<std::string> names;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0 && items[i].first == items[i - 1].first) throw std::invalid_argument(items[i].first + ": duplicate path");
        names.insert(items[i].first);
    }
    for (const auto& it : items) {
        for (size_t s = it.first.find('/'); s != std::string::npos; s = it.first.find('/', s + 1))
            if (names.count(it.first.substr(0, s))) throw std::invalid_argument(it.first.substr(0, s) + ": a file and a directory share the name");
    }
    const size_t n = items.size();
    std::string table;
    for (const auto& it : items) table += it.first;
    const size_t index_len = pad4(n * 20 + table.size());
    std::string index, data;
    size_t path_off = n * 20;
    for (const auto& it : items) {
        put32(index, static_cast<uint32_t>(path_off));
        put32(index, static_cast<uint32_t>(it.first.size()));
        put32(index, static_cast<uint32_t>(data.size()));
        put32(index, static_cast<uint32_t>(it.second.size()));
        put32(index, crc32_update(0, it.second.data(), it.second.size()));
        path_off += it.first.size();
        data += it.second;
        data.append(pad4(it.second.size()) - it.second.size(), '\0');
    }
    index += table;
    index.append(index_len - index.size(), '\0');
    const std::string body = index + data;
    std::string head = "RPK1";
    put16(head, 1);
    put16(head, 128);
    put32(head, seq);
    put32(head, static_cast<uint32_t>(n));
    put32(head, 128);
    put32(head, static_cast<uint32_t>(index_len));
    put32(head, static_cast<uint32_t>(128 + index_len));
    put32(head, static_cast<uint32_t>(data.size()));
    head.append(reinterpret_cast<const char*>(tree), 20);
    head.append(reinterpret_cast<const char*>(cfgr), 20);
    head += sha256(body);
    put32(head, 0);
    head.append(16, '\0');
    put32(head, crc32_update(0, head.data(), head.size()));  // header_crc32 over bytes 0..123; written last
    return head + body;
}

PackReader mem_reader(const std::string& image) {
    auto rd = [](void* ctx, uint32_t off, void* buf, uint32_t len) -> bool {
        const std::string& s = *static_cast<const std::string*>(ctx);
        if (static_cast<uint64_t>(off) + len > s.size()) return false;
        if (len) std::memcpy(buf, s.data() + off, len);
        return true;
    };
    return PackReader{rd, const_cast<std::string*>(&image)};
}

}  // namespace cfgt
