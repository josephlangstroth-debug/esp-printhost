// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>
namespace ph::kc::chan {
class EventLog {             // channel E; rows are kept in memory and written at the end (hooks.py commit_channels); `i` = the row's index at write time
public:
    size_t load_object(std::string_view name, std::string_view module, const char* by);   // returns the row's handle (its index now)
    void drop(size_t handle);                                 // removes the row; later rows shift down (hooks.py `del events[k]`)
    void load_hit(std::string_view name, const char* by);
    void add_object(std::string_view name, const char* by);
    void timer(const char* op, const char* owner, double wake);            // op: register | unregister | update
    void event_handler(std::string_view event, const char* owner);
    void send_event(std::string_view event, const std::vector<std::string>& handlers);
    void invoke(std::string_view event, const char* owner);
    void gcode_cmd(const char* op, std::string_view cmd, const char* owner_or_null);   // op: register | unregister; null owner writes JSON null
    void shutdown(std::string_view msg);
    void config_end(size_t k_rows);
    size_t size() const;
    std::vector<std::string> lines() const;                   // the rows as write_jsonl writes them (with `i`, without the line end): for the unit tests (TestPrinter::e_rows)
    void write_jsonl(std::FILE* f) const;
private:
    std::vector<std::string> rows_;                           // each row rendered without its `"i":N,` prefix (the index is prepended on read and write)
};
}  // namespace ph::kc::chan
