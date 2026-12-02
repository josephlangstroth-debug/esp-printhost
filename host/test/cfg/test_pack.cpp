// SPDX-License-Identifier: GPL-3.0-only
// RPK1 pack format, PackBackend and the A/B slot choice (plan Task 14, gate G5). Binary vectors: vectors/pack/small.rpk and small.json
// (written by gen_unit_vectors.py --update pack from the Python builder host/tools/ratos_pack.py).
#include "tests.h"
#include "testkit.h"

#include "pack_writer.h"
#include "result_json.h"
#include "sha256.h"

#include "ph/cfg/crc32.h"
#include "ph/cfg/pack.h"
#include "ph/cfg/vfs.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace cfgt {

using namespace ph::cfg;
using nlohmann::json;

namespace {

std::string read_binary(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        std::printf("missing vector file: %s\n", path.c_str());
        CHECK(false);
        return std::string();
    }
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

std::string universal(const std::string& s) {
    std::string r;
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

std::string pack_dir() { return std::string(vector_dir()) + "/pack/"; }

json read_small_json() {
    std::string t = read_binary(pack_dir() + "small.json");
    return t.empty() ? json::object() : json::parse(t);
}

std::string pattern_bytes(const json& spec) {
    const size_t n = spec["len"].get<size_t>();
    const std::string pat = spec["pattern"].get<std::string>();
    std::string s(n, '\0');
    if (pat == "counter") {
        for (size_t i = 0; i < n; ++i) s[i] = static_cast<char>(i & 0xFF);
    } else if (pat.compare(0, 5, "fill:") == 0) {
        std::fill(s.begin(), s.end(), static_cast<char>(std::stoi(pat.substr(5), nullptr, 16)));
    } else {
        CHECK(false);
    }
    return s;
}

std::string spec_text(const json& c) {
    if (c.contains("text")) return c["text"].get<std::string>();
    std::string r;
    for (int i = 0; i < c["count"].get<int>(); ++i) r += c["repeat"].get<std::string>();
    return r;
}

void hex20(const std::string& hex, uint8_t out[20]) {
    const std::string raw = hex_decode(hex);
    CHECK(raw.size() == 20);
    std::memcpy(out, raw.data(), 20);
}

std::vector<std::pair<std::string, std::string>> small_files(const json& doc) {
    std::vector<std::pair<std::string, std::string>> files;
    for (const json& f : doc["files"]) files.emplace_back(f["path"].get<std::string>(), spec_text(f["content"]));
    return files;
}

uint32_t rd32(const std::string& s, size_t off) {
    uint32_t v = 0;
    for (int i = 3; i >= 0; --i) v = (v << 8) | static_cast<uint8_t>(s[off + i]);
    return v;
}
void wr32(std::string& s, size_t off, uint32_t v) {
    for (int i = 0; i < 4; ++i) s[off + i] = static_cast<char>((v >> (8 * i)) & 0xFF);
}
void fix_header_crc(std::string& img) { wr32(img, 124, crc32_update(0, img.data(), 124)); }

int open_image(const std::string& img, PackBackend& pb, uint32_t slot = 0xFFFFFFFFu) {
    return PackBackend::open(mem_reader(img), slot == 0xFFFFFFFFu ? static_cast<uint32_t>(img.size()) : slot, pb);
}

}  // namespace

void test_crc32_matches_zlib_vectors() {
    auto cases = read_jsonl(std::string(vector_dir()) + "/unit/crc32.jsonl");
    CHECK(cases.size() >= 60);
    for (const json& c : cases) {
        const json& in = c["in"];
        const std::string data = in.contains("hex") ? hex_decode(in["hex"].get<std::string>()) : pattern_bytes(in);
        const uint32_t got = crc32_update(0, data.data(), data.size());
        if (got != c["expect"].get<uint32_t>()) std::printf("crc32 mismatch %s: %08x != %08x\n", c["id"].get<std::string>().c_str(), got, c["expect"].get<uint32_t>());
        CHECK(got == c["expect"].get<uint32_t>());
        // continuing over two halves gives the same value
        const size_t h = data.size() / 3;
        CHECK(crc32_update(crc32_update(0, data.data(), h), data.data() + h, data.size() - h) == got);
    }
}

void test_pack_writer_bytes_equal_python_builder() {
    json doc = read_small_json();
    const std::string want = read_binary(pack_dir() + "small.rpk");
    uint8_t tree[20], cfgr[20];
    hex20(doc["tree_commit"].get<std::string>(), tree);
    hex20(doc["configurator_commit"].get<std::string>(), cfgr);
    const auto files = small_files(doc);
    CHECK(files.size() == 14);
    const std::string got = pack_build(files, doc["seq"].get<uint32_t>(), tree, cfgr);
    CHECK(got.size() == want.size());
    CHECK(got == want);
    // the same files in another order give the same bytes
    auto rev = files;
    std::reverse(rev.begin(), rev.end());
    CHECK(pack_build(rev, doc["seq"].get<uint32_t>(), tree, cfgr) == want);
    // normalize == false keeps the CR line ends: a different image, the same layout
    CHECK(pack_build(files, 5, tree, cfgr, false) != want);
    // refusals name the path
    bool threw = false;
    try {
        pack_build({{"bad.cfg", "\xff"}}, 1, tree, cfgr);
    } catch (const std::invalid_argument& e) {
        threw = std::string(e.what()).find("bad.cfg") != std::string::npos;
    }
    CHECK(threw);
    for (const char* bad : {"", "/x", "x/", "a//b", "a/./b", "a/../b"}) {
        threw = false;
        try {
            pack_build({{bad, "x"}}, 1, tree, cfgr);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        CHECK(threw);
    }
    // SHA-256 against hashlib (vectors written by the generator)
    CHECK(doc["sha256_vectors"].size() >= 15);
    for (const json& v : doc["sha256_vectors"]) {
        const std::string data = pattern_bytes(v["in"]);
        CHECK(sha256_hex(data) == v["sha256"].get<std::string>());
        CHECK(sha256(data).size() == 32);
    }
}

void test_pack_header_fields_and_crc() {
    json doc = read_small_json();
    const std::string img = read_binary(pack_dir() + "small.rpk");
    CHECK(img.size() == doc["image_size"].get<size_t>());
    CHECK(img.size() > 128);
    CHECK(img.compare(0, 4, "RPK1") == 0);
    CHECK(static_cast<uint8_t>(img[4]) == 1 && img[5] == 0);      // version 1
    CHECK(static_cast<uint8_t>(img[6]) == 128 && img[7] == 0);    // header_len
    const json& h = doc["header"];
    CHECK(rd32(img, 8) == h["seq"].get<uint32_t>());
    CHECK(rd32(img, 12) == h["file_count"].get<uint32_t>() && rd32(img, 12) == 14);
    CHECK(rd32(img, 16) == 128 && rd32(img, 16) == h["index_off"].get<uint32_t>());
    CHECK(rd32(img, 20) == h["index_len"].get<uint32_t>());
    CHECK(rd32(img, 24) == h["data_off"].get<uint32_t>() && rd32(img, 24) == 128 + rd32(img, 20));
    CHECK(rd32(img, 28) == h["data_len"].get<uint32_t>());
    CHECK(rd32(img, 20) % 4 == 0 && rd32(img, 28) % 4 == 0);
    CHECK(img.size() == static_cast<size_t>(rd32(img, 24)) + rd32(img, 28));
    CHECK(std::string(img, 32, 20) == hex_decode(doc["tree_commit"].get<std::string>()));
    CHECK(std::string(img, 52, 20) == hex_decode(doc["configurator_commit"].get<std::string>()));
    CHECK(sha256_hex(std::string_view(img).substr(128)) == h["sha256"].get<std::string>());
    CHECK(std::string(img, 72, 32) == hex_decode(h["sha256"].get<std::string>()));
    CHECK(rd32(img, 104) == 0);  // flags
    CHECK(std::all_of(img.begin() + 108, img.begin() + 124, [](char c) { return c == 0; }));
    CHECK(rd32(img, 124) == crc32_update(0, img.data(), 124));
    // every index entry as the JSON describes it: crc32 and size of the stored bytes, paths strictly ascending
    const size_t count = rd32(img, 12);
    std::string last;
    size_t i = 0;
    for (const json& f : doc["files"]) {
        const size_t e = 128 + 20 * i++;
        const std::string path = img.substr(128 + rd32(img, e), rd32(img, e + 4));
        CHECK(path == f["path"].get<std::string>());
        CHECK(last < path);
        last = path;
        CHECK(rd32(img, e + 12) == f["size"].get<uint32_t>());
        CHECK(rd32(img, e + 16) == f["crc32"].get<uint32_t>());
    }
    CHECK(i == count);
    PackBackend pb;
    PackInfo info;
    CHECK(PackBackend::open(mem_reader(img), static_cast<uint32_t>(img.size()), pb, &info) == kPackOk);
    CHECK(info.seq == 5 && info.file_count == 14);
    CHECK(std::string(reinterpret_cast<const char*>(info.sha256), 32) == hex_decode(h["sha256"].get<std::string>()));
}

void test_pack_open_rejects_each_corruption() {
    const std::string good = read_binary(pack_dir() + "small.rpk");
    PackBackend pb;
    CHECK(open_image(good, pb) == kPackOk);
    struct Case {
        const char* name;
        int want;
        void (*mutate)(std::string&);
    };
    const Case cases[] = {
        {"magic", -1, [](std::string& s) { s[0] ^= 1; }},
        {"version", -2, [](std::string& s) { s[4] ^= 1; }},
        {"header_len", -3, [](std::string& s) { s[6] ^= 1; }},
        {"crc", -4, [](std::string& s) { s[124] ^= 1; }},
        {"seq_changed_without_crc_fix", -4, [](std::string& s) { s[8] ^= 1; }},
        {"tree_commit_changed_without_crc_fix", -4, [](std::string& s) { s[40] ^= 1; }},
        {"index_off", -5, [](std::string& s) { s[16] ^= 1; fix_header_crc(s); }},
        {"index_len_not_multiple_of_4", -5, [](std::string& s) { wr32(s, 20, rd32(s, 20) + 1); fix_header_crc(s); }},
        {"data_off", -5, [](std::string& s) { wr32(s, 24, rd32(s, 24) + 4); fix_header_crc(s); }},
        {"data_len_past_slot", -5, [](std::string& s) { wr32(s, 28, rd32(s, 28) + 4); fix_header_crc(s); }},
        {"data_len_not_multiple_of_4", -5, [](std::string& s) { wr32(s, 28, rd32(s, 28) - 1); fix_header_crc(s); }},
        {"file_count_too_large", -5, [](std::string& s) { wr32(s, 12, 0x01000000u); fix_header_crc(s); }},
        {"entry_order_swapped", -6, [](std::string& s) {
             for (int i = 0; i < 20; ++i) std::swap(s[128 + i], s[128 + 20 + i]);
         }},
        {"path_offset_past_table", -6, [](std::string& s) { wr32(s, 128 + 20 * 3, rd32(s, 20) - 2); }},
        {"path_offset_inside_entries", -6, [](std::string& s) { wr32(s, 128 + 20 * 3, 20); }},
        {"path_length_zero", -6, [](std::string& s) { wr32(s, 128 + 20 * 2 + 4, 0); }},
        {"data_range_past_data_len", -6, [](std::string& s) { wr32(s, 128 + 20 * 5 + 12, rd32(s, 28)); }},
        {"data_offset_past_data_len", -6, [](std::string& s) { wr32(s, 128 + 20 * 5 + 8, rd32(s, 28) + 4); }},
        {"leading_slash_in_path", -6, [](std::string& s) { s[128 + rd32(s, 128 + 20 * 7)] = '/'; }},
        {"nul_in_path", -6, [](std::string& s) { s[128 + rd32(s, 128 + 20 * 7) + 1] = '\0'; }},
    };
    for (const Case& c : cases) {
        std::string img = good;
        c.mutate(img);
        PackBackend p;
        const int got = open_image(img, p);
        if (got != c.want) std::printf("corruption %s: got %d want %d\n", c.name, got, c.want);
        CHECK(got == c.want);
    }
    // a slot smaller than the image, an unreadable header, a slot smaller than a header
    PackBackend p;
    CHECK(open_image(good, p, static_cast<uint32_t>(good.size()) - 4) == kPackRanges);
    CHECK(open_image(good, p, 64) == kPackHeader);
    PackReader failing{[](void*, uint32_t, void*, uint32_t) { return false; }, nullptr};
    CHECK(PackBackend::open(failing, 4096, p) == kPackHeader);
    // erased flash (0xFF) is not a pack
    CHECK(open_image(std::string(4096, '\xff'), p) == kPackMagic);
    CHECK(open_image(std::string(4096, '\0'), p) == kPackMagic);
}

void test_pack_pick_slot_prefers_higher_seq_and_survives_torn_header() {
    json doc = read_small_json();
    uint8_t tree[20], cfgr[20];
    hex20(doc["tree_commit"].get<std::string>(), tree);
    hex20(doc["configurator_commit"].get<std::string>(), cfgr);
    auto files = small_files(doc);
    std::string a = pack_build(files, 3, tree, cfgr);
    auto other = files;
    other.emplace_back("only-in-b.cfg", "[b]\n");
    std::string b = pack_build(other, 4, tree, cfgr);
    const uint32_t sa = static_cast<uint32_t>(a.size()), sb = static_cast<uint32_t>(b.size());
    PackBackend out;
    CHECK(pick_slot(mem_reader(a), sa, mem_reader(b), sb, out) == 1);
    CHECK(out.stat("/only-in-b.cfg") == NodeKind::File);
    std::string b_torn = b;
    std::fill(b_torn.begin(), b_torn.begin() + 128, '\0');  // the header is written last: a torn write leaves it unwritten
    PackBackend out2;
    CHECK(pick_slot(mem_reader(a), sa, mem_reader(b_torn), sb, out2) == 0);
    CHECK(out2.stat("/only-in-b.cfg") == NodeKind::None && out2.stat("/a.cfg") == NodeKind::File);
    std::string a_torn = a;
    std::fill(a_torn.begin(), a_torn.begin() + 128, '\0');
    PackBackend out3;
    CHECK(pick_slot(mem_reader(a_torn), sa, mem_reader(b), sb, out3) == 1);
    PackBackend out4;
    CHECK(pick_slot(mem_reader(a_torn), sa, mem_reader(b_torn), sb, out4) == -1);
    // equal seq prefers A
    std::string b_same = pack_build(other, 3, tree, cfgr);
    PackBackend out5;
    CHECK(pick_slot(mem_reader(a), sa, mem_reader(b_same), static_cast<uint32_t>(b_same.size()), out5) == 0);
    CHECK(out5.stat("/only-in-b.cfg") == NodeKind::None);
    // a higher seq in A wins over B
    std::string a_high = pack_build(files, 9, tree, cfgr);
    PackBackend out6;
    CHECK(pick_slot(mem_reader(a_high), static_cast<uint32_t>(a_high.size()), mem_reader(b), sb, out6) == 0);
    // a slot with a bad header never wins even with the higher seq
    std::string b_bad = pack_build(other, 99, tree, cfgr);
    b_bad[0] = 'X';
    PackBackend out7;
    CHECK(pick_slot(mem_reader(a), sa, mem_reader(b_bad), static_cast<uint32_t>(b_bad.size()), out7) == 0);
}

void test_pack_file_crc_mismatch_is_kFsIo() {
    std::string img = read_binary(pack_dir() + "small.rpk");
    const size_t at = img.find("[a]\nx: 1\n");
    CHECK(at != std::string::npos && at > 128);
    img[at + 1] = 'q';  // data byte flipped, index and header untouched
    PackBackend pb;
    CHECK(open_image(img, pb) == kPackOk);  // per-file CRCs are not checked at open
    std::string out = "stale";
    CHECK(pb.read("/a.cfg", out, 1000) == kFsIo);
    CHECK(out.empty());
    CHECK(pb.read("/a-b.cfg", out, 1000) == kFsOk && out == "[a_b]\ny: 2\n");
    // a reader that fails in the data area is kFsIo as well
    struct Ctx {
        const std::string* img;
        uint32_t fail_from;
    } ctx{nullptr, 0};
    const std::string good = read_binary(pack_dir() + "small.rpk");
    ctx.img = &good;
    ctx.fail_from = rd32(good, 24);  // data_off
    PackReader rd{[](void* c, uint32_t off, void* buf, uint32_t len) {
                      Ctx* x = static_cast<Ctx*>(c);
                      if (off >= x->fail_from || off + len > x->img->size()) return false;
                      std::memcpy(buf, x->img->data() + off, len);
                      return true;
                  },
                  &ctx};
    PackBackend pb2;
    CHECK(PackBackend::open(rd, static_cast<uint32_t>(good.size()), pb2) == kPackOk);
    CHECK(pb2.read("/a.cfg", out, 1000) == kFsIo && out.empty());
}

void test_pack_read_too_big_and_is_dir_and_not_found() {
    const std::string img = read_binary(pack_dir() + "small.rpk");
    PackBackend pb;
    CHECK(open_image(img, pb) == kPackOk);
    std::string out = "stale";
    CHECK(pb.read("/big.cfg", out, 69999) == kFsTooBig);
    CHECK(out.empty());  // never partial
    CHECK(pb.read("/big.cfg", out, 70000) == kFsOk && out.size() == 70000);
    CHECK(pb.read("/empty.cfg", out, 0) == kFsOk && out.empty());
    CHECK(pb.read("/crlf.cfg", out, 1000) == kFsOk && out == "[c]\nk: v\nlone\ncr\n");  // converted at build time
    CHECK(pb.read("/d1", out, 1000) == kFsIsDir);
    CHECK(pb.read("/d1/d2", out, 1000) == kFsIsDir);
    CHECK(pb.read("/", out, 1000) == kFsIsDir);
    CHECK(pb.read("/nope.cfg", out, 1000) == kFsNotFound);
    CHECK(pb.read("/a.cfg/x", out, 1000) == kFsNotFound);
    CHECK(pb.read("a.cfg", out, 1000) == kFsNotFound);  // relative
    CHECK(pb.read("/d1/", out, 1000) == kFsNotFound);   // a trailing slash is not a path
    CHECK(pb.read("", out, 1000) == kFsNotFound);
    CHECK(pb.read("/\xc3\xa9.cfg", out, 1000) == kFsOk && out == "[e_acute]\nname: caf\xc3\xa9\n");
}

void test_pack_list_and_stat_match_mem_backend() {
    json doc = read_small_json();
    const std::string img = read_binary(pack_dir() + "small.rpk");
    PackBackend pb;
    CHECK(open_image(img, pb) == kPackOk);
    MemBackend mem;
    std::vector<std::string> probes = {"/", "/d1", "/d1/d2", "/d1/d2/d3", "/d", "/d1x", "/d1/d", "/d1/d2/d3/deep", "/nope", "/a.cfg/x", "/\xc3\x89.cfg",
                                       "/\xc3\xa9", "/A.cfg", "/zz", "/y", "/a", "/a-", "/b", "/d2", "/d1/d2/o", "/big.cfgx", "/e", "/\xc3", "/z", "/z.cf", "/d1/a", "/d1/d2/two", "/d1/d2/d3/d", "/q/r/s"};
    for (const json& f : doc["files"]) {
        const std::string p = "/" + f["path"].get<std::string>();
        mem.put(p, universal(spec_text(f["content"])));
        probes.push_back(p);
        if (p.size() > 2) probes.push_back(p.substr(0, p.size() - 1));  // a proper prefix of a name
    }
    CHECK(probes.size() >= 40 + 14);
    int files = 0, dirs = 0, nones = 0;
    for (const std::string& p : probes) {
        CHECK(pb.stat(p) == mem.stat(p));
        switch (pb.stat(p)) {
            case NodeKind::File: ++files; break;
            case NodeKind::Dir: ++dirs; break;
            case NodeKind::None: ++nones; break;
        }
        std::vector<std::string> a, b;
        const bool la = pb.list(p, a), lb = mem.list(p, b);
        CHECK(la == lb);
        std::sort(a.begin(), a.end());
        std::sort(b.begin(), b.end());
        if (a != b) std::printf("list differs at %s\n", p.c_str());
        CHECK(a == b);
        std::string ra, rb;
        const int ca = pb.read(p, ra, 100000), cb = mem.read(p, rb, 100000);
        CHECK(ca == cb);
        CHECK(ra == rb || ca != kFsOk);
    }
    CHECK(files == 14 && dirs >= 4 && nones >= 20);
    std::vector<std::string> names;
    CHECK(pb.list("/d1", names) && names.size() == 2 && names[0] == "a.cfg" && names[1] == "d2");  // element-wise: a vector temporary trips a GCC 15 false positive
    CHECK(pb.list("/", names) && names.size() == 11);  // d1 counted once, d1.cfg and d1-x.cfg separately
    // a trailing slash is not a path for the pack (MemBackend normalises it away)
    CHECK(pb.stat("/d1/") == NodeKind::None && pb.stat("/a.cfg/") == NodeKind::None && pb.stat("//d1") == NodeKind::None);
    CHECK(!pb.list("/d1/", names) && !pb.list("/a.cfg", names) && names.empty());
}

void test_pack_path_equals_directory_path_for_reader_vectors() {
    int replayed = 0, overlay = 0;
    for (const char* group : {"parser", "include", "autosave"}) {
        for (const json& c : read_jsonl(std::string(vector_dir()) + "/reader/" + group + ".jsonl")) {
            bool has_empty_dir = false;
            for (auto it = c["files"].begin(); it != c["files"].end(); ++it)
                if (it.key().size() > 3 && it.key().compare(0, 3, "/v/") == 0 && it.key().back() == '/') has_empty_dir = true;
            const json direct = run_reader_case(c);
            const json packed = run_reader_case(c, true);
            if (direct != packed) std::printf("via pack differs: %s\n  direct %s\n  packed %s\n", c["id"].get<std::string>().c_str(), direct.dump().substr(0, 300).c_str(),
                                              packed.dump().substr(0, 300).c_str());
            CHECK(direct == packed);
            ++replayed;
            if (has_empty_dir) ++overlay;
        }
    }
    CHECK(replayed >= 250);
    std::printf("replayed=%d excluded=0 (empty-directory cases with a memory overlay for the directory: %d)\n", replayed, overlay);
}

}  // namespace cfgt
