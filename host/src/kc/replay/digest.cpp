// SPDX-License-Identifier: GPL-3.0-only
#include <ph/kc/digest.h>
#include <ph/kc/pyvlq.h>
#include <stdexcept>

namespace ph::kc {

namespace {

std::string hex_of(Sha256 copy) {   // by value: finalising a copy leaves the running state usable
    uint8_t d[32];
    copy.final(d);
    static const char hex[] = "0123456789abcdef";
    std::string s(64, '0');
    for (int i = 0; i < 32; i++) { s[2 * i] = hex[d[i] >> 4]; s[2 * i + 1] = hex[d[i] & 15]; }
    return s;
}

void put_le64(uint8_t* p, uint64_t v) {
    for (int i = 0; i < 8; i++) p[i] = static_cast<uint8_t>(v >> (8 * i));
}

}  // namespace

void Digest::add(const McuMsg& m) {
    if (m.bytes.size() > 255) throw std::length_error("Digest::add: payload longer than 255 bytes");
    const uint8_t len = static_cast<uint8_t>(m.bytes.size());
    uint8_t clocks[16];
    put_le64(clocks, m.min_clock);
    put_le64(clocks + 8, m.req_clock);
    pay_.update(&len, 1);
    full_.update(&len, 1);
    batch_.update(&len, 1);
    if (len) {
        pay_.update(m.bytes.data(), len);
        full_.update(m.bytes.data(), len);
        batch_.update(m.bytes.data(), len);
    }
    full_.update(clocks, sizeof clocks);
    msgs++;

    if (queue_step_msgid_ < 0 && set_dir_msgid_ < 0) return;
    const uint8_t* buf = m.bytes.data();
    const size_t n = m.bytes.size();
    size_t pos = 0;
    int64_t msgid = 0;
    if (!PyVlq::decode(buf, n, pos, false, msgid)) return;
    if (msgid == queue_step_msgid_) {
        int64_t oid, interval, count, add;   // queue_step oid=%c interval=%u count=%hu add=%hi
        if (PyVlq::decode(buf, n, pos, false, oid) && PyVlq::decode(buf, n, pos, false, interval) &&
            PyVlq::decode(buf, n, pos, true, count) && PyVlq::decode(buf, n, pos, true, add)) {
            queue_step++;
            steps += static_cast<uint64_t>(count < 0 ? -count : count);
        }
    } else if (msgid == set_dir_msgid_) {
        set_next_step_dir++;
    }
}

void Digest::end_batch() {
    static const uint8_t mark = 0xFF;
    batch_.update(&mark, 1);
}

void Digest::set_tags(int32_t queue_step_msgid, int32_t set_next_step_dir_msgid) {
    queue_step_msgid_ = queue_step_msgid;
    set_dir_msgid_ = set_next_step_dir_msgid;
}

void Digest::reset() {
    msgs = queue_step = set_next_step_dir = steps = 0;
    pay_ = Sha256();
    full_ = Sha256();
    batch_ = Sha256();
}

std::string Digest::d_pay_hex() const { return hex_of(pay_); }
std::string Digest::d_full_hex() const { return hex_of(full_); }
std::string Digest::d_batch_hex() const { return hex_of(batch_); }

}  // namespace ph::kc
