// SPDX-License-Identifier: GPL-3.0-only
// Channel E (contract 4.13 and 5.3): one pre-rendered text per row, kept without its index; the index is prepended when the rows are read
// or written, so that dropping a row shifts the later ones as hooks.py does.
#include <ph/kc/chan_e.h>
#include <ph/kc/chan_json.h>
#include <stdexcept>
#include <utility>

namespace ph::kc::chan {

namespace {

void put_str(std::string& out, std::string_view s) { json_str(out, s); }

void put_label(std::string& out, const char* s) {   // a label is never null on the C++ side; null still writes JSON null, as gcode_cmd needs
    if (s) json_str(out, s); else out += "null";
}

std::string with_index(size_t i, const std::string& row) { return "{\"i\":" + std::to_string(i) + "," + row; }

}  // namespace

size_t EventLog::load_object(std::string_view name, std::string_view module, const char* by) {
    std::string r = "\"ev\":\"load_object\",\"name\":"; put_str(r, name); r += ",\"module\":"; put_str(r, module); r += ",\"by\":"; put_label(r, by); r += '}';
    rows_.push_back(std::move(r));
    return rows_.size() - 1;
}

void EventLog::drop(size_t handle) {
    if (handle >= rows_.size()) throw std::out_of_range("EventLog::drop: no such row");
    rows_.erase(rows_.begin() + static_cast<std::ptrdiff_t>(handle));
}

void EventLog::load_hit(std::string_view name, const char* by) {
    std::string r = "\"ev\":\"load_hit\",\"name\":"; put_str(r, name); r += ",\"by\":"; put_label(r, by); r += '}';
    rows_.push_back(std::move(r));
}

void EventLog::add_object(std::string_view name, const char* by) {
    std::string r = "\"ev\":\"add_object\",\"name\":"; put_str(r, name); r += ",\"by\":"; put_label(r, by); r += '}';
    rows_.push_back(std::move(r));
}

void EventLog::timer(const char* op, const char* owner, double wake) {
    std::string r = "\"ev\":\"timer\",\"op\":"; put_label(r, op); r += ",\"owner\":"; put_label(r, owner); r += ",\"wake\":"; json_real(r, wake); r += '}';
    rows_.push_back(std::move(r));
}

void EventLog::event_handler(std::string_view event, const char* owner) {
    std::string r = "\"ev\":\"event_handler\",\"event\":"; put_str(r, event); r += ",\"owner\":"; put_label(r, owner); r += '}';
    rows_.push_back(std::move(r));
}

void EventLog::send_event(std::string_view event, const std::vector<std::string>& handlers) {
    std::string r = "\"ev\":\"send_event\",\"event\":"; put_str(r, event); r += ",\"handlers\":[";
    for (size_t k = 0; k < handlers.size(); k++) { if (k) r += ','; put_str(r, handlers[k]); }
    r += "]}";
    rows_.push_back(std::move(r));
}

void EventLog::invoke(std::string_view event, const char* owner) {
    std::string r = "\"ev\":\"invoke\",\"event\":"; put_str(r, event); r += ",\"owner\":"; put_label(r, owner); r += '}';
    rows_.push_back(std::move(r));
}

void EventLog::gcode_cmd(const char* op, std::string_view cmd, const char* owner_or_null) {
    std::string r = "\"ev\":\"gcode_cmd\",\"op\":"; put_label(r, op); r += ",\"cmd\":"; put_str(r, cmd); r += ",\"owner\":"; put_label(r, owner_or_null); r += '}';
    rows_.push_back(std::move(r));
}

void EventLog::shutdown(std::string_view msg) {
    std::string r = "\"ev\":\"shutdown\",\"msg\":"; put_str(r, msg); r += '}';
    rows_.push_back(std::move(r));
}

void EventLog::config_end(size_t k_rows) {
    rows_.push_back("\"ev\":\"config_end\",\"k\":" + std::to_string(k_rows) + "}");
}

size_t EventLog::size() const { return rows_.size(); }

std::vector<std::string> EventLog::lines() const {
    std::vector<std::string> out;
    out.reserve(rows_.size());
    for (size_t i = 0; i < rows_.size(); i++) out.push_back(with_index(i, rows_[i]));
    return out;
}

void EventLog::write_jsonl(std::FILE* f) const {
    for (size_t i = 0; i < rows_.size(); i++) {
        const std::string line = with_index(i, rows_[i]) + "\n";
        if (std::fwrite(line.data(), 1, line.size(), f) != line.size()) throw std::runtime_error("EventLog::write_jsonl: write error");
    }
}

}  // namespace ph::kc::chan
