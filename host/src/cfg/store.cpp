// SPDX-License-Identifier: GPL-3.0-only
#include "ph/cfg/store.h"

#include "ph/cfg/pyrules.h"

#include <algorithm>
#include <cstring>
#include <new>

namespace ph::cfg {

namespace {
void* default_alloc(size_t n) { return ::operator new(n); }
void free_chunk(char* p) { ::operator delete(p); }
}  // namespace

// ---- Arena ----

Arena::Arena(AllocFn alloc, size_t chunk) : alloc_(alloc ? alloc : default_alloc), chunk_(chunk ? chunk : 64 * 1024) {}

Arena::Chunk Arena::make_chunk(size_t cap, uint32_t base) {
    Chunk c;
    c.base = base;
    c.cap = cap;
    c.used = 0;
    c.data = std::unique_ptr<char, void (*)(char*)>(static_cast<char*>(alloc_(cap)), free_chunk);
    return c;
}

Arena::Arena(const Arena& o) : alloc_(o.alloc_), chunk_(o.chunk_), bytes_(o.bytes_), next_base_(o.next_base_) {
    chunks_.reserve(o.chunks_.size());
    for (const Chunk& c : o.chunks_) {
        Chunk n = make_chunk(c.cap, c.base);
        n.used = c.used;
        if (c.used) std::memcpy(n.data.get(), c.data.get(), c.used);
        chunks_.push_back(std::move(n));
    }
}

Arena& Arena::operator=(const Arena& o) {
    if (this != &o) {
        Arena t(o);
        *this = std::move(t);
    }
    return *this;
}

Span Arena::put(std::string_view s) {
    if (s.empty()) return Span{};
    size_t need = s.size();
    if (chunks_.empty() || chunks_.back().cap - chunks_.back().used < need) {
        size_t cap = need > chunk_ ? need : chunk_;
        chunks_.push_back(make_chunk(cap, next_base_));
        next_base_ += static_cast<uint32_t>(cap);
    }
    Chunk& c = chunks_.back();
    std::memcpy(c.data.get() + c.used, s.data(), need);
    Span r{c.base + static_cast<uint32_t>(c.used), static_cast<uint32_t>(need)};
    c.used += need;
    bytes_ += need;
    return r;
}

void Arena::compact(std::vector<Span*>& refs) {
    std::sort(refs.begin(), refs.end(), [](const Span* a, const Span* b) { return a->off < b->off; });
    Arena n(alloc_, chunk_);
    size_t ci = 0;
    for (Span* r : refs) {
        if (r->len == 0) {
            *r = Span{};
            continue;
        }
        while (ci + 1 < chunks_.size() && r->off >= chunks_[ci + 1].base) chunks_[ci++].data.reset();  // every span of that chunk is copied
        const Chunk& c = chunks_[ci];
        *r = n.put(std::string_view(c.data.get() + (r->off - c.base), r->len));
    }
    *this = std::move(n);
}

std::string_view Arena::view(Span s) const {
    if (s.len == 0) return {};
    auto it = std::upper_bound(chunks_.begin(), chunks_.end(), s.off, [](uint32_t off, const Chunk& c) { return off < c.base; });
    if (it == chunks_.begin()) return {};
    --it;
    return std::string_view(it->data.get() + (s.off - it->base), s.len);
}

// ---- ConfigStore ----

// 16 KB chunks: at most 16 KB of unused tail at any time (64 KB chunks cost about 50 KB on the baseline, gate G8).
constexpr size_t kStoreChunkBytes = 16 * 1024;

ConfigStore::ConfigStore(const Limits& lim, Arena::AllocFn alloc) : lim_(lim), alloc_(alloc), arena_(alloc, kStoreChunkBytes) {}

uint16_t ConfigStore::add_file(std::string_view path) {
    files_.emplace_back(path);
    return static_cast<uint16_t>(files_.size() - 1);
}

const SectionRec* ConfigStore::lookup(std::string_view section) const {
    auto it = index_.find(std::string(section));
    return it == index_.end() ? nullptr : &sections_[it->second];
}

const SectionRec* ConfigStore::find(std::string_view section) const { return lookup(section); }

bool ConfigStore::has_section(std::string_view s) const { return lookup(s) != nullptr; }

bool ConfigStore::has_option(std::string_view section, std::string_view option) const {
    std::string o = ascii_lower(option);
    auto in = [&](const SectionRec& s) {
        for (const OptionRec& r : s.opts)
            if (name_of(r) == o) return true;
        return false;
    };
    if (section.empty() || section == "DEFAULT") return in(defaults_);
    const SectionRec* s = lookup(section);
    if (!s) return false;
    return in(*s) || in(defaults_);
}

std::optional<std::string_view> ConfigStore::get_raw(std::string_view section, std::string_view option) const {
    std::string o = ascii_lower(option);
    auto in = [&](const SectionRec& s) -> std::optional<std::string_view> {
        for (const OptionRec& r : s.opts)
            if (name_of(r) == o) return value_of(r);
        return std::nullopt;
    };
    // RawConfigParser.get: only "DEFAULT" or an existing section is valid; "" is NoSectionError unless a section named "" was add_section'ed
    if (section == "DEFAULT") return in(defaults_);
    const SectionRec* s = lookup(section);
    if (!s) return std::nullopt;
    if (auto v = in(*s)) return v;
    return in(defaults_);
}

void ConfigStore::options(std::string_view section, std::vector<std::string_view>& out) const {
    out.clear();
    const SectionRec* s = lookup(section);
    if (!s) return;
    for (const OptionRec& r : s->opts) out.push_back(name_of(r));
    for (const OptionRec& r : defaults_.opts) {
        std::string_view n = name_of(r);
        if (std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
    }
}

std::string_view ConfigStore::name_of(const SectionRec& s) const { return arena_.view(s.name); }
std::string_view ConfigStore::name_of(const OptionRec& o) const { return arena_.view(o.name); }
std::string_view ConfigStore::value_of(const OptionRec& o) const { return arena_.view(o.value); }

SectionRec& ConfigStore::open_section(std::string_view name, Origin where) {
    if (name == "DEFAULT") return defaults_;
    auto it = index_.find(std::string(name));
    if (it != index_.end()) return sections_[it->second];
    if (overflow_) return scratch_;
    if (sections_.size() >= lim_.max_sections) {
        overflow_ = "ph-limit-sections";
        return scratch_;
    }
    if (arena_.bytes() + name.size() > lim_.max_arena_bytes) {
        overflow_ = "ph-limit-text";
        return scratch_;
    }
    SectionRec r;
    r.name = arena_.put(name);
    r.origin = where;
    sections_.push_back(std::move(r));
    index_.emplace(std::string(name), static_cast<uint32_t>(sections_.size() - 1));
    return sections_.back();
}

void ConfigStore::set_value(SectionRec& s, std::string_view lower_name, std::string_view value, Origin where) {
    if (overflow_ || &s == &scratch_) return;
    for (OptionRec& r : s.opts) {
        if (arena_.view(r.name) == lower_name) {
            if (arena_.bytes() + value.size() > lim_.max_arena_bytes) {
                overflow_ = "ph-limit-text";
                return;
            }
            garbage_ += r.value.len;
            r.value = arena_.put(value);
            r.origin = where;
            return;
        }
    }
    if (option_count_ >= lim_.max_options) {
        overflow_ = "ph-limit-options";
        return;
    }
    if (arena_.bytes() + lower_name.size() + value.size() > lim_.max_arena_bytes) {
        overflow_ = "ph-limit-text";
        return;
    }
    OptionRec r;
    r.name = arena_.put(lower_name);
    r.value = arena_.put(value);
    r.origin = where;
    s.opts.push_back(r);
    ++option_count_;
}

bool ConfigStore::add_section(std::string_view name) {
    if (name == "DEFAULT" || lookup(name)) return false;
    const size_t before = sections_.size();
    open_section(name, Origin{});
    return sections_.size() == before + 1;
}

bool ConfigStore::set_checked(std::string_view section, std::string_view lower_name, std::string_view value, Origin where) {
    if (overflow_) return false;
    // RawConfigParser.add_section(section) when it is absent (also for ""), then set(): "" and "DEFAULT" write into [DEFAULT]
    const bool new_section = section != "DEFAULT" && !lookup(section);
    SectionRec* target = nullptr;
    if (section.empty() || section == "DEFAULT") target = &defaults_;
    else if (!new_section) target = &sections_[index_.find(std::string(section))->second];
    size_t need = 0, new_opts = 0;
    if (new_section) {
        if (sections_.size() >= lim_.max_sections) return false;
        need += section.size();
    }
    bool exists = false;
    if (target)
        for (const OptionRec& r : target->opts)
            if (arena_.view(r.name) == lower_name) exists = true;
    if (exists) need += value.size();
    else {
        new_opts = 1;
        need += lower_name.size() + value.size();
    }
    if (option_count_ + new_opts > lim_.max_options) return false;
    if (garbage_ > kGarbageCompact || arena_.bytes() + need > lim_.max_arena_bytes) freeze();
    if (arena_.bytes() + need > lim_.max_arena_bytes) return false;
    // everything fits: the calls below cannot hit a limit, so nothing is half done
    if (new_section) open_section(section, where);  // also the empty section "" that Klipper's add_section('') creates
    SectionRec& rec = (section.empty() || section == "DEFAULT") ? defaults_ : open_section(section, where);
    set_value(rec, lower_name, value, where);
    return true;
}

bool ConfigStore::remove_section(std::string_view name) {
    auto it = index_.find(std::string(name));
    if (it == index_.end()) return false;
    const uint32_t at = it->second;
    option_count_ -= sections_[at].opts.size();
    garbage_ += sections_[at].name.len;
    for (const OptionRec& r : sections_[at].opts) garbage_ += r.name.len + r.value.len;
    sections_.erase(sections_.begin() + at);
    index_.clear();
    for (uint32_t i = 0; i < sections_.size(); ++i) index_.emplace(std::string(name_of(sections_[i])), i);
    return true;
}

std::string ConfigStore::write_config_string() const {
    std::string out;
    auto section = [&](std::string_view name, const SectionRec& s) {
        out += '[';
        out += name;
        out += "]\n";
        for (const OptionRec& r : s.opts) {
            out += name_of(r);
            out += " = ";
            for (char c : value_of(r)) {
                out += c;
                if (c == '\n') out += '\t';
            }
            out += '\n';
        }
        out += '\n';
    };
    if (!defaults_.opts.empty()) section("DEFAULT", defaults_);
    for (const SectionRec& s : sections_) section(name_of(s), s);
    return std::string(py_strip(out));
}

void ConfigStore::freeze() {
    std::vector<Span*> refs;
    refs.reserve(defaults_.opts.size() * 2 + sections_.size() * 2 + 64);
    auto add = [&](SectionRec& s, bool named) {
        if (named) refs.push_back(&s.name);
        for (OptionRec& r : s.opts) {
            refs.push_back(&r.name);
            refs.push_back(&r.value);
        }
    };
    add(defaults_, false);
    for (SectionRec& s : sections_) add(s, true);
    arena_.compact(refs);
    garbage_ = 0;
}

}  // namespace ph::cfg
