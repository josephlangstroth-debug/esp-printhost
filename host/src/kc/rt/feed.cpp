// SPDX-License-Identifier: GPL-3.0-only
// Feed: scripted pipe. See include/ph/kc/feed.h.
#include <ph/kc/feed.h>
#include <algorithm>

namespace ph::kc {

namespace {
// absolute time of an offset after t0; kNever stays kNever (never a double add of t0 to the sentinel)
double abs_time(double t0, double after) { return after == kNever ? kNever : t0 + after; }
}  // namespace

Feed::Feed(double t0, std::vector<FeedChunk> chunks, double eof_at) : eof_(abs_time(t0, eof_at)) {
    for (auto& c : chunks)
        items_.push_back(Item{abs_time(t0, c.at), std::move(c.bytes)});
    std::stable_sort(items_.begin(), items_.end(), [](const Item& a, const Item& b) { return a.at < b.at; });
}

// the chunks are sorted by time, so the first non-empty one at or after idx_ is the earliest that can carry data
bool Feed::unread_arrived(double now) const {
    for (size_t i = idx_; i < items_.size(); i++)
        if (!items_[i].bytes.empty()) return items_[i].at <= now;
    return false;
}

bool Feed::readable(double now) const { return unread_arrived(now) || eof_ <= now; }

bool Feed::at_eof(double now) const { return eof_ <= now && !unread_arrived(now); }

bool Feed::eof_reached(double now) const { return eof_ <= now; }

size_t Feed::read(double now, uint8_t* buf, size_t cap) {
    size_t n = 0;
    while (n < cap) {
        while (idx_ < items_.size() && items_[idx_].bytes.empty() && items_[idx_].at <= now) idx_++;   // arrived empty chunks are consumed
        if (!unread_arrived(now)) break;
        const std::string& s = items_[idx_].bytes;
        size_t take = std::min(cap - n, s.size() - off_);
        std::copy(s.begin() + off_, s.begin() + off_ + take, buf + n);
        n += take;
        off_ += take;
        if (off_ == s.size()) { idx_++; off_ = 0; }
    }
    return n;
}

double Feed::next_arrival(double now) const {
    double best = kNever;
    for (size_t i = idx_; i < items_.size(); i++)
        if (items_[i].at > now) { best = items_[i].at; break; }
    if (eof_ > now && eof_ < best) best = eof_;
    return best;
}

}  // namespace ph::kc
