// SPDX-License-Identifier: GPL-3.0-only
// The raw configuration store: the state of configparser.RawConfigParser after reading (sections, options, [DEFAULT]) held in
// a chunked arena, with the origin (file, true line) of every section and option. No exceptions.
#pragma once
#include "ph/cfg/limits.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ph::cfg {

struct Span {
    uint32_t off = 0, len = 0;
};
struct Origin {
    uint16_t file = 0;  // index into ConfigStore::files()
    uint32_t line = 0;  // true 1-based line
};

// Chunked byte arena; offsets are global. Chunks are obtained from AllocFn (default ::operator new) and released with
// ::operator delete, so a custom AllocFn must return operator-new compatible memory (for instance a counting wrapper).
// Copying an Arena copies its bytes (the autosave state of a later task copies a whole store).
class Arena {
  public:
    using AllocFn = void* (*)(size_t);
    explicit Arena(AllocFn alloc = nullptr, size_t chunk = 64 * 1024);
    Arena(const Arena& o);
    Arena& operator=(const Arena& o);
    Arena(Arena&&) noexcept = default;
    Arena& operator=(Arena&&) noexcept = default;
    Span put(std::string_view s);  // never straddles chunks; a value larger than the chunk gets its own
    std::string_view view(Span s) const;
    size_t bytes() const { return bytes_; }  // live + orphaned
    // Rebuilds the arena with only the bytes that `refs` point at and updates every span. The old chunks are consumed in offset order and
    // each is released as soon as its last span is copied, so the peak is the old arena plus one new chunk, not twice the arena.
    void compact(std::vector<Span*>& refs);

  private:
    struct Chunk {
        uint32_t base = 0;
        size_t cap = 0, used = 0;
        std::unique_ptr<char, void (*)(char*)> data{nullptr, nullptr};
    };
    Chunk make_chunk(size_t cap, uint32_t base);
    AllocFn alloc_;
    size_t chunk_;
    size_t bytes_ = 0;
    uint32_t next_base_ = 0;
    std::vector<Chunk> chunks_;
};

struct OptionRec {
    Span name;   // lower-cased
    Span value;
    Origin origin;
};
struct SectionRec {
    Span name;   // as written
    std::vector<OptionRec> opts;
    Origin origin;
};

class ConfigStore {  // = RawConfigParser state
  public:
    explicit ConfigStore(const Limits& = Limits{}, Arena::AllocFn = nullptr);
    uint16_t add_file(std::string_view path);  // appends to files(), returns its index
    const std::vector<std::string>& files() const { return files_; }
    const std::vector<SectionRec>& sections() const { return sections_; }  // first-appearance order, [DEFAULT] not included
    const SectionRec& defaults() const { return defaults_; }
    const SectionRec* find(std::string_view section) const;  // case-sensitive; nullptr for "DEFAULT"
    bool has_section(std::string_view s) const;              // false for "DEFAULT"
    // RawConfigParser.has_option: an EMPTY section name or "DEFAULT" tests [DEFAULT] only; else own options then [DEFAULT]; the option is ASCII lower-cased.
    bool has_option(std::string_view section, std::string_view option) const;
    std::optional<std::string_view> get_raw(std::string_view section, std::string_view option) const;  // own, then [DEFAULT]; "DEFAULT" tests [DEFAULT]; nullopt for a missing section, "" included (NoSectionError)
    void options(std::string_view section, std::vector<std::string_view>& out) const;  // own in order, then [DEFAULT] keys not already present
    std::string_view name_of(const SectionRec&) const;
    std::string_view name_of(const OptionRec&) const;
    std::string_view value_of(const OptionRec&) const;
    // Existing, new, or defaults() for exactly "DEFAULT". After an overflow a name not yet present returns a scratch section that is never stored.
    SectionRec& open_section(std::string_view name, Origin where);
    // Replaces in its FIRST position (value and origin), else appends. Stores nothing once overflow() is set.
    void set_value(SectionRec& s, std::string_view lower_name, std::string_view value, Origin where);
    std::string_view overflow() const { return overflow_ ? overflow_ : ""; }  // "" or "ph-limit-sections" / "ph-limit-options" / "ph-limit-text"
    // add_section(section) when absent + set(section, option, value) of RawConfigParser (""/"DEFAULT" write into [DEFAULT]), ALL OR NOTHING:
    // every limit is checked first and false is returned with the store untouched (overflow() is NOT set). Orphaned arena bytes are
    // reclaimed with freeze() when they exceed kGarbageCompact or when the value would not fit otherwise (views taken earlier are invalidated).
    bool set_checked(std::string_view section, std::string_view lower_name, std::string_view value, Origin where);
    // RawConfigParser.add_section: false for "DEFAULT", for an existing name, and when a store limit is hit (overflow() is then set).
    bool add_section(std::string_view name);
    // RawConfigParser.remove_section: true when the section existed. Its options leave the count; the arena bytes stay until freeze().
    bool remove_section(std::string_view name);
    // build_config_string (configfile.py:158-161): RawConfigParser.write, then str.strip(). [DEFAULT] first when it has options, each section
    // "[name]\n", each option "name = value" (every '\n' of the value followed by a tab), a blank line after each section.
    std::string write_config_string() const;
    void freeze();  // rebuilds the arena from live records only (orphans dropped), rewrites the Spans
    size_t arena_bytes() const { return arena_.bytes(); }

  private:
    const SectionRec* lookup(std::string_view section) const;
    Limits lim_;
    Arena::AllocFn alloc_;
    Arena arena_;
    std::vector<std::string> files_;
    std::vector<SectionRec> sections_;
    SectionRec defaults_;
    SectionRec scratch_;
    std::unordered_map<std::string, uint32_t> index_;
    static constexpr size_t kGarbageCompact = 64 * 1024;
    size_t option_count_ = 0;
    size_t garbage_ = 0;  // orphaned arena bytes since the last freeze()
    const char* overflow_ = nullptr;
};

}  // namespace ph::cfg
