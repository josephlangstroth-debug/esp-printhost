// SPDX-License-Identifier: GPL-3.0-only
// Channel K (contract 4.13): the (g, text) pairs of the responses the host wrote, rendered as {"i":n,"g":g,"text":"..."} on read and write.
#include <ph/kc/chan_json.h>
#include <ph/kc/chan_k.h>
#include <stdexcept>

namespace ph::kc::chan {

namespace {

std::string render(size_t i, const std::pair<int64_t, std::string>& row) {
    std::string r = "{\"i\":" + std::to_string(i) + ",\"g\":" + std::to_string(row.first) + ",\"text\":";
    json_str(r, row.second);
    r += '}';
    return r;
}

}  // namespace

void KLog::write(std::string_view text, int64_t g) { rows_.emplace_back(g, std::string(text)); }

size_t KLog::size() const { return rows_.size(); }

std::vector<std::string> KLog::lines() const {
    std::vector<std::string> out;
    out.reserve(rows_.size());
    for (size_t i = 0; i < rows_.size(); i++) out.push_back(render(i, rows_[i]));
    return out;
}

void KLog::write_jsonl(std::FILE* f) const {
    for (size_t i = 0; i < rows_.size(); i++) {
        const std::string line = render(i, rows_[i]) + "\n";
        if (std::fwrite(line.data(), 1, line.size(), f) != line.size()) throw std::runtime_error("KLog::write_jsonl: write error");
    }
}

}  // namespace ph::kc::chan
