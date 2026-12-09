// SPDX-License-Identifier: GPL-3.0-only
// Task P1.13: the chelper facade and SinkQueue (contract section 3.5, amendment 66), unit prefix chelper_.
// The two D2 tests port scenarios 1 and 4 of the seed harness (host/tools/kc_num/seed/harness.c) with the same constants; their digest is the
// FNV-1a of the StepCompress history tuples exactly as harness.c:47-59 computes it (the numbers are those of x86-64: the kc targets build
// with -ffp-contract=off, so aarch64 gives the same).
#include "../kctest.h"
#include <ph/kc/chelper.h>
#include <ph/kc/mcu_msg.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

extern "C" {
#include <kc_shim.h>
#include "list.h"
#include "msgblock.h"
#include "serialqueue.h"
#include "trapq.h"
}

using namespace ph::kc;
using namespace ph::kc::chelper;

namespace {

// a payload as its VLQ integers (msgblock.c parse_int), the first one being the message id
std::vector<int64_t> vlqs(const std::vector<uint8_t>& b) {
    std::vector<int64_t> out;
    size_t i = 0;
    while (i < b.size()) {
        uint8_t c = b[i++];
        uint32_t v = c & 0x7f;
        if ((c & 0x60) == 0x60) v |= static_cast<uint32_t>(-0x20);
        while ((c & 0x80) && i < b.size()) {
            c = b[i++];
            v = (v << 7) | (c & 0x7f);
        }
        out.push_back(static_cast<int32_t>(v));
    }
    return out;
}

std::string bs(const std::vector<uint8_t>& b) { return std::string(b.begin(), b.end()); }   // bytes as a string, for KC_CHECK_EQ

std::string js(const std::vector<int64_t>& v) {                                                   // "31,5,2"
    std::string s;
    for (size_t i = 0; i < v.size(); i++) s += (i ? "," : "") + std::to_string(v[i]);
    return s;
}

int64_t tag_of(const McuMsg& m) {
    std::vector<int64_t> v = vlqs(m.bytes);
    return v.empty() ? -1 : v[0];
}

// a one-integer message whose single byte is the value (0..95): a readable tag
queue_message* tagged(uint32_t tag) {
    uint32_t v[1] = {tag};
    return message_alloc_and_encode(v, 1);
}

const uint32_t kMaxError = static_cast<uint32_t>(0.000025 * 168e6);   // harness.c mk(): the 25 us step error at 168 MHz
const int32_t kQueueStep = 22, kSetDir = 21;

// the scene of chelper_x_move_reaches_sink: one 10 mm cruise on X at 100 mm/s, 0.0125 mm per step, flushed through queue q
void run_x_move(SinkQueue& q, uint32_t oid, bool shaped) {
    Trapq tq;
    StepCompress sc(oid);
    sc.fill(4200, kQueueStep, kSetDir);
    StepperKinematics base = StepperKinematics::cartesian('x');
    StepperKinematics sk = shaped ? StepperKinematics::input_shaper() : StepperKinematics::cartesian('x');
    if (shaped) {
        KC_CHECK_EQ(sk.set_sk(base), 0);
        KC_CHECK_EQ(sk.set_shaper_params('x', 0, nullptr, nullptr), 0);   // zero pulses: the shaper passes the move through unchanged
    }
    sk.set_trapq(&tq);
    sk.set_stepcompress(&sc, 0.0125);
    StepperSync ss(q.raw(), {&sc}, 64);
    ss.set_time(0.0, 168e6);
    tq.append(0.0, 0.0, 0.1, 0.0, 0, 0, 0, 1, 0, 0, 0, 100, 0);
    KC_CHECK_EQ(sk.generate_steps(1.0), 0);
    KC_CHECK_EQ(ss.flush(168000000, 0), 0);
}

// what a record must agree on between two runs (the shim queue id of a batch member is a process counter and differs)
std::vector<std::string> shape(const RecordingSink& s, size_t from = 0) {
    std::vector<std::string> out;
    for (size_t i = from; i < s.records().size(); i++) {
        const McuMsg& m = s.records()[i].msg;
        out.push_back(std::string(m.bytes.begin(), m.bytes.end()) + "|" + std::to_string(m.min_clock) + "|" + std::to_string(m.req_clock) + "|" +
                      (m.from_python ? "py" : "batch"));
    }
    return out;
}

// ---- the seed harness, scenarios 0 (X home) and 3 (40 mm squares with E and pressure advance)

uint64_t fnv(uint64_t h, uint64_t v) {
    for (int i = 0; i < 8; i++) {
        h ^= (v >> (8 * i)) & 0xff;
        h *= 1099511628211ULL;
    }
    return h;
}

struct Stepper {
    std::unique_ptr<StepCompress> sc;
    std::unique_ptr<StepperKinematics> sk;   // declared after sc: freed first
};

Stepper mk(StepperKinematics sk, double step_dist, uint32_t oid) {
    Stepper s;
    s.sc = std::make_unique<StepCompress>(oid);
    s.sc->fill(kMaxError, kQueueStep, kSetDir);
    sk.set_stepcompress(s.sc.get(), step_dist);
    s.sk = std::make_unique<StepperKinematics>(std::move(sk));
    return s;
}

// harness.c trap(): a trapezoid start_v -> cruise_v -> end_v over dist, as the 13 trapq_append arguments after the trapq (print_time, accel_t,
// cruise_t, decel_t, start x y z, axes_r x y z, start_v, cruise_v, accel); the end time is g[0] + g[1] + g[2] + g[3], left to right
std::array<double, 13> trap_args(double t, double sx, double sy, double sz, double rx, double ry, double rz, double dist, double sv, double cv,
                                 double ev, double accel) {
    double ad = (cv * cv - sv * sv) / (2 * accel), dd = (cv * cv - ev * ev) / (2 * accel);
    double cd = dist - ad - dd;
    double at = (cv - sv) / accel, ct = cd / cv, dt = (cv - ev) / accel;
    return {t, at, ct, dt, sx, sy, sz, rx, ry, rz, sv, cv, accel};
}

void append_to(Trapq& tq, const std::array<double, 13>& g) {
    tq.append(g[0], g[1], g[2], g[3], g[4], g[5], g[6], g[7], g[8], g[9], g[10], g[11], g[12]);
}

void append_to(::trapq* tq, const std::array<double, 13>& g) {
    ::trapq_append(tq, g[0], g[1], g[2], g[3], g[4], g[5], g[6], g[7], g[8], g[9], g[10], g[11], g[12]);
}

// harness.c trap() on a Trapq; returns the end time
double trap(Trapq& tq, double t, double sx, double sy, double sz, double rx, double ry, double rz, double dist, double sv, double cv, double ev,
            double accel) {
    const std::array<double, 13> g = trap_args(t, sx, sy, sz, rx, ry, rz, dist, sv, cv, ev, accel);
    append_to(tq, g);
    return g[0] + g[1] + g[2] + g[3];
}

struct D2Result {
    std::vector<long> steps, cmds;
    uint64_t digest = 0;
    size_t records = 0, queue_steps = 0, dirs = 0, batch_members = 0;
};

D2Result run_d2(int which, double t_start = 1.0) {
    RecordingSink sink;
    SinkQueue q(sink);
    Trapq tq, etq;
    std::vector<Stepper> st;
    std::unique_ptr<StepperSync> ss;
    double t = t_start;
    if (which == 0) {                       // X homing 275 mm @50, accel 3000
        st.push_back(mk(StepperKinematics::cartesian('x'), 1 / 320.0, 1));
        st[0].sk->set_trapq(&tq);
        t = trap(tq, t_start, 0, 0, 0, 1, 0, 0, 275, 0, 50, 0, 3000);
    } else {                                // print: 40 mm squares at 60 mm/s, junction 5 mm/s, X, Y and E with pressure advance
        st.push_back(mk(StepperKinematics::cartesian('x'), 1 / 320.0, 1));
        st.push_back(mk(StepperKinematics::cartesian('y'), 1 / 320.0, 2));
        st.push_back(mk(StepperKinematics::extruder(), 1 / 2298.03, 3));
        st[0].sk->set_trapq(&tq);
        st[1].sk->set_trapq(&tq);
        st[2].sk->set_trapq(&etq);
        st[2].sk->set_pressure_advance(0.0, 0.03, 0.02);
        double ex = 0;
        double xs[4] = {1, 0, -1, 0}, ys[4] = {0, 1, 0, -1};
        double x = 10, y = 10, tt = t;
        st[0].sk->set_position(x, y, 0);
        st[1].sk->set_position(x, y, 0);
        for (int k = 0; k < 40; k++) {
            int d = k % 4;
            double ratio = 0.01;
            double t0 = tt;
            tt = trap(tq, tt, x, y, 0, xs[d], ys[d], 0, 40, 5, 60, 5, 3000);
            // extruder trapq: x is the E position, y a flag
            double acc = 3000 * ratio, sv = 5 * ratio, cv = 60 * ratio;
            double ad = (60. * 60 - 25) / (2 * 3000.), dd = ad, cd = 40 - ad - dd;
            etq.append(t0, (60 - 5) / 3000.0, cd / 60, (60 - 5) / 3000.0, ex, 0, 0, 1, 1, 0, sv, cv, acc);
            ex += 40 * ratio;
            x += 40 * xs[d];
            y += 40 * ys[d];
        }
        t = tt;
    }
    std::vector<StepCompress*> scs;
    for (Stepper& s : st) scs.push_back(s.sc.get());
    ss = std::make_unique<StepperSync>(q.raw(), scs, 500);
    ss->set_time(0.0, 168e6);
    // mimic the toolhead: 0.5 s batches
    double ft = 0;
    while (ft < t + 0.1) {
        ft += 0.5;
        for (Stepper& s : st) KC_CHECK_EQ(s.sk->generate_steps(ft), 0);
        KC_CHECK_EQ(ss->flush(static_cast<uint64_t>(ft * 168e6), 0), 0);
    }

    D2Result r;
    uint64_t dig = 1469598103934665603ULL;
    std::vector<PullHistorySteps> hist(200000);
    for (Stepper& s : st) {
        long steps = 0, cmds = 0;
        int c = s.sc->extract_old(hist.data(), 200000, 0, UINT64_MAX);
        uint64_t d = 1469598103934665603ULL;
        for (int j = 0; j < c; j++) {
            const PullHistorySteps& h = hist[static_cast<size_t>(j)];
            steps += std::labs(h.step_count);
            cmds++;
            d = fnv(d, h.first_clock);
            d = fnv(d, h.last_clock);
            d = fnv(d, static_cast<uint64_t>(h.start_position));
            d = fnv(d, static_cast<uint64_t>(static_cast<int64_t>(h.step_count)));
            d = fnv(d, static_cast<uint64_t>(static_cast<int64_t>(h.interval)));
            d = fnv(d, static_cast<uint64_t>(static_cast<int64_t>(h.add)));
        }
        dig = fnv(dig, d);
        r.steps.push_back(steps);
        r.cmds.push_back(cmds);
    }
    r.digest = dig;
    r.records = sink.records().size();
    for (const auto& rec : sink.records()) {
        int64_t tag = tag_of(rec.msg);
        if (tag == kQueueStep) r.queue_steps++;
        if (tag == kSetDir) r.dirs++;
        if (!rec.msg.from_python) r.batch_members++;
    }
    return r;
}

struct ErrorHookGuard {
    std::vector<std::string> lines;
    ErrorHookGuard() { set_error_hook([this](const std::string& s) { lines.push_back(s); }); }
    ~ErrorHookGuard() { set_error_hook(nullptr); }
};

}  // namespace

KC_TEST(chelper_trapq_extract_roundtrip) {
    Trapq tq;
    tq.append(1.0, 0.1, 0.2, 0.1, 0, 0, 0, 1, 0, 0, 0, 10, 100);
    tq.finalize_moves(10.0, -1.0);
    PullMove raw[8];
    int n = tq.extract_old(raw, 8, 0, 100);
    KC_CHECK_EQ(n >= 3 ? 1 : 0, 1);
    if (n < 3) return;
    std::vector<PullMove> p(raw, raw + n);
    std::stable_sort(p.begin(), p.end(), [](const PullMove& a, const PullMove& b) { return a.print_time < b.print_time; });
    size_t i = 0;
    while (i < p.size() && !(p[i].move_t == 0.1 && p[i].start_v == 0 && p[i].accel == 100)) i++;
    KC_CHECK_EQ(i + 2 < p.size() ? 1 : 0, 1);
    if (i + 2 >= p.size()) return;
    KC_CHECK_BITS_EQ(p[i].print_time, 1.0);
    KC_CHECK_BITS_EQ(p[i].move_t, 0.1);
    KC_CHECK_BITS_EQ(p[i].start_v, 0.0);
    KC_CHECK_BITS_EQ(p[i].accel, 100.0);
    KC_CHECK_BITS_EQ(p[i].x_r, 1.0);
    KC_CHECK_BITS_EQ(p[i + 1].print_time, 1.0 + 0.1);
    KC_CHECK_BITS_EQ(p[i + 1].move_t, 0.2);
    KC_CHECK_BITS_EQ(p[i + 1].start_v, 10.0);
    KC_CHECK_BITS_EQ(p[i + 1].accel, 0.0);
    KC_CHECK_BITS_EQ(p[i + 2].print_time, (1.0 + 0.1) + 0.2);
    KC_CHECK_BITS_EQ(p[i + 2].move_t, 0.1);
    KC_CHECK_BITS_EQ(p[i + 2].start_v, 10.0);
    KC_CHECK_BITS_EQ(p[i + 2].accel, -100.0);
}

// PR9 (plan 3 T0.3): the facade's padded allocation (chelper.cpp padded_trapq_alloc) builds the same trapq as the vendored trapq_alloc: the
// same two sentinels and an empty history, a zero pad in front, and the same moves out of the same appends
KC_TEST(chelper_trapq_matches_raw_alloc) {
    Trapq a; ::trapq* f = a.raw(); ::trapq* raw = ::trapq_alloc();
    for (::trapq* q : {f, raw}) {                                    // (2) two nodes, a zero head sentinel, a NEVER_TIME tail, an empty history
        int n = 0; for (::list_node* p = q->moves.root.next; p != &q->moves.root; p = p->next) n++;
        KC_CHECK_EQ(n, 2);
        const ::move* head = reinterpret_cast<const ::move*>(reinterpret_cast<const char*>(q->moves.root.next) - offsetof(::move, node));
        const ::move* tail = reinterpret_cast<const ::move*>(reinterpret_cast<const char*>(q->moves.root.prev) - offsetof(::move, node));
        const char zero[offsetof(::move, node)] = {};
        KC_CHECK_EQ(std::memcmp(head, zero, sizeof zero), 0);
        KC_CHECK_BITS_EQ(tail->print_time, 9999999999999999.9); KC_CHECK_BITS_EQ(tail->move_t, 9999999999999999.9);
        KC_CHECK_EQ(std::memcmp(&tail->start_v, zero, offsetof(::move, node) - offsetof(::move, start_v)), 0);   // every other field zero
        KC_CHECK_EQ(list_empty(&q->history) != 0, true);
    }
    const unsigned char* base = reinterpret_cast<const unsigned char*>(f);                 // (3) the kTrapqPad bytes in front of the facade's trapq are zero
    const size_t pad = (sizeof(::move) + 15) & ~static_cast<size_t>(15);
    for (size_t i = 1; i <= pad; i++) KC_CHECK_EQ(static_cast<int>(base[-static_cast<std::ptrdiff_t>(i)]), 0);
    const double acc = 3000;                                                                 // (4) three trapezoids of the helper's formula on both
    auto a1 = trap_args(1.0, 0, 0, 0, 1, 0, 0, 40, 0, 60, 5, acc);
    auto a2 = trap_args(a1[0] + a1[1] + a1[2] + a1[3], 40, 0, 0, 0, 1, 0, 20, 5, 60, 5, acc);
    auto a3 = trap_args(a2[0] + a2[1] + a2[2] + a2[3], 40, 20, 0, -1, 0, 0, 40, 5, 60, 0, acc);
    for (const auto& g : {a1, a2, a3}) { append_to(a, g); append_to(raw, g); }
    a.finalize_moves(10.0, -1.0); ::trapq_finalize_moves(raw, 10.0, -1.0);
    PullMove pa[16]; ::pull_move pr[16];
    int na = a.extract_old(pa, 16, 0.0, 100.0), nr = ::trapq_extract_old(raw, pr, 16, 0.0, 100.0);
    KC_CHECK_EQ(na, nr); KC_CHECK_EQ(na > 0, true); KC_CHECK_EQ(sizeof(PullMove), sizeof(::pull_move));
    KC_CHECK_EQ(std::memcmp(pa, pr, sizeof(::pull_move) * static_cast<size_t>(na)), 0);
    ::trapq_free(raw);                                                                       // (5)
}

KC_TEST(chelper_x_move_reaches_sink) {
    RecordingSink sink;
    SinkQueue q(sink);
    run_x_move(q, 7, false);
    const auto& r = sink.records();
    KC_CHECK_EQ(r.size() >= 2 ? 1 : 0, 1);
    if (r.size() < 2) return;
    KC_CHECK_EQ(tag_of(r[0].msg), 21);                  // set_next_step_dir before the queue_steps
    const std::vector<int64_t> dir = vlqs(r[0].msg.bytes);   // set_next_step_dir oid dir
    KC_CHECK_EQ(dir.size(), 3u);
    if (dir.size() == 3) KC_CHECK_EQ(dir[1], 7);              // oid
    int64_t count = 0, dirs = 0;
    for (const auto& rec : r) {
        KC_CHECK_EQ(rec.msg.from_python ? 1 : 0, 0);
        KC_CHECK_EQ(rec.phase, 'C');
        int64_t tag = tag_of(rec.msg);
        if (tag == kSetDir) dirs++;
        else {
            KC_CHECK_EQ(tag, 22);
            std::vector<int64_t> v = vlqs(rec.msg.bytes);
            KC_CHECK_EQ(v.size(), 5u);                  // queue_step oid interval count add
            if (v.size() == 5) count += v[3];
        }
    }
    KC_CHECK_EQ(dirs, 1);
    KC_CHECK_EQ(count >= 799 && count <= 801 ? 1 : 0, 1);   // 10 mm at 0.0125 mm per step is 800 steps
}

KC_TEST(chelper_d2_x_home_digest) {
    D2Result r = run_d2(0);
    KC_CHECK_EQ(r.steps.size(), 1u);
    if (r.steps.size() != 1) return;
    KC_CHECK_EQ(r.steps[0], 88000L);
    KC_CHECK_EQ(r.cmds[0], 25L);                        // history tuples, what the harness prints as cmds
    KC_CHECK_EQ(r.queue_steps, 25u);                    // messages: 25 queue_step and one set_next_step_dir
    KC_CHECK_EQ(r.dirs, 1u);
    KC_CHECK_EQ(r.records, 26u);
    KC_CHECK_EQ(r.batch_members, 26u);
    KC_CHECK_EQ(r.digest, 0xcde6ee6adb27158dULL);
}

// Known harness quirk (not a defect of this port): with pressure advance on and the first extruder move at print_time <= 1.0, the vendored
// kin_extruder.c:103 (pa_range_integrate, "start += prev->move_t") walks back past the trapq head sentinel and reads the memory in front of
// the trapq, a heap-buffer-overflow read that real Klipper has too. Trapq therefore allocates a zeroed pad in front of the struct (chelper.cpp),
// so the read is defined and heap history cannot reach a step (chelper_trapq_pad_shields_pa_read). This scenario starts the extruder at t = 1.0, as the seed harness does, so
// the digest below stays comparable with it. The digest is identical on x86-64 musl, aarch64 and glibc whatever ran before.
// An ASan build therefore compiles kin_extruder.c without -fsanitize=address (cmake/kc/p1.cmake, KC_SANITIZE), UBSan stays on.
// chelper_d2_squares_pa_late_start below is the clean twin.
KC_TEST(chelper_d2_squares_pa_digest) {
    D2Result r = run_d2(3);
    KC_CHECK_EQ(r.steps.size(), 3u);
    if (r.steps.size() != 3) return;
    KC_CHECK_EQ(r.steps[0], 256000L);
    KC_CHECK_EQ(r.cmds[0], 306L);
    KC_CHECK_EQ(r.steps[1], 256000L);
    KC_CHECK_EQ(r.cmds[1], 305L);
    KC_CHECK_EQ(r.steps[2], 37896L);
    KC_CHECK_EQ(r.cmds[2], 808L);
    KC_CHECK_EQ(r.digest, 0x3a6951591aaf4661ULL);
}

// Regression of the order sensitivity found at the P1.15 review: the read in front of the trapq must not see heap history. Fill the heap with
// 0xFF, free it (the freed chunks are what malloc hands out next), then run the same scenario: the digest must not move, and the pad in front
// of a fresh Trapq reads as zeros.
KC_TEST(chelper_trapq_pad_shields_pa_read) {
    {
        std::vector<void*> junk;
        for (size_t sz = 16; sz <= 4096; sz += 8) {
            for (int k = 0; k < 4; k++) {
                void* p = std::malloc(sz);
                if (!p) continue;
                std::memset(p, 0xFF, sz);
                junk.push_back(p);
            }
        }
        for (size_t i = junk.size(); i-- > 0;) std::free(junk[i]);
    }
    Trapq tq;
    const unsigned char* base = reinterpret_cast<const unsigned char*>(tq.raw());
    bool zero = true;
    for (size_t i = 1; i <= sizeof(struct move); i++) zero = zero && base[-static_cast<std::ptrdiff_t>(i)] == 0;
    KC_CHECK_EQ(zero, true);
    D2Result r = run_d2(3);
    KC_CHECK_EQ(r.steps.size(), 3u);
    if (r.steps.size() != 3) return;
    KC_CHECK_EQ(r.steps[2], 37896L);
    KC_CHECK_EQ(r.cmds[2], 808L);
    KC_CHECK_EQ(r.digest, 0x3a6951591aaf4661ULL);
}

// Clean twin of the scenario above: the same squares, first move at t = 2.0 (the first null move then starts at 1.0, and the smoothing
// window never walks past the head sentinel), so a sanitizer run covers pressure advance without the vendored out-of-bounds read.
KC_TEST(chelper_d2_squares_pa_late_start) {
    D2Result r = run_d2(3, 2.0);
    KC_CHECK_EQ(r.steps.size(), 3u);
    if (r.steps.size() != 3) return;
    KC_CHECK_EQ(r.steps[0], 256000L);
    KC_CHECK_EQ(r.cmds[0], 306L);
    KC_CHECK_EQ(r.steps[1], 256000L);
    KC_CHECK_EQ(r.cmds[1], 305L);
    KC_CHECK_EQ(r.steps[2], 37896L);
    KC_CHECK_EQ(r.cmds[2], 808L);
    KC_CHECK_EQ(r.digest, 0x6087f2f67a5b384aULL);   // own pin (no seed twin); the clocks are shifted by one second, so it differs from the t = 1.0 digest
}

KC_TEST(chelper_error_hook_counts) {
    ErrorHookGuard hook;
    RecordingSink sink;
    SinkQueue q(sink);
    StepCompress sc(7);
    sc.fill(4200, kQueueStep, kSetDir);
    // 0x7fffffff needs 5 VLQ bytes: 20 words are 100 bytes, over the 59-byte payload limit
    std::vector<uint32_t> bad(20, 0x7fffffffu);
    uint32_t before = error_count();
    KC_CHECK_EQ(sc.queue_msg(bad.data(), 20), 0);
    KC_CHECK_EQ(hook.lines.size(), 1u);
    if (hook.lines.size() == 1) KC_CHECK_EQ(hook.lines[0], std::string("Encode error"));
    KC_CHECK_EQ(error_count(), before + 1);

    // the failed message stays queued with length 0: flushed with a good one, it reaches the sink first and empty
    const uint32_t good[3] = {1, 2, 3};
    KC_CHECK_EQ(sc.queue_msg(good, 3), 0);
    StepperSync ss(q.raw(), {&sc}, 8);
    KC_CHECK_EQ(ss.flush(1000, 0), 0);
    const auto& r = sink.records();
    KC_CHECK_EQ(r.size(), 2u);
    if (r.size() == 2) {
        KC_CHECK_EQ(r[0].msg.bytes.size(), 0u);
        KC_CHECK_EQ(bs(r[1].msg.bytes), std::string("\x01\x02\x03"));
    }
    KC_CHECK_EQ(error_count(), before + 1);
}

KC_TEST(chelper_two_queues_one_sink) {
    // the reference: the x move through one queue
    std::vector<std::string> want;
    {
        RecordingSink one;
        SinkQueue q(one);
        run_x_move(q, 7, false);
        want = shape(one);
    }
    KC_CHECK_EQ(want.size() >= 2 ? 1 : 0, 1);

    RecordingSink sink;
    SinkQueue A(sink);
    SinkQueue B(sink);                                  // constructed last: a hook registered per queue would belong to B
    command_queue* a1 = A.alloc_command_queue();
    command_queue* b1 = B.alloc_command_queue();
    command_queue* a2 = A.alloc_command_queue();
    // sink ids are dense in allocation order across both queues; read them off from_python messages (cq is the sink id)
    uint8_t p1[1] = {1}, p2[1] = {2}, p3[1] = {3}, p4[1] = {4};
    serialqueue_send(A.raw(), a1, p1, 1, 0, 0, 0);
    serialqueue_send(B.raw(), b1, p2, 1, 0, 0, 0);
    serialqueue_send(A.raw(), a2, p3, 1, 0, 0, 0);
    serialqueue_send(B.raw(), a1, p4, 1, 0, 0, 0);      // a queue another SinkQueue allocated resolves too
    KC_CHECK_EQ(sink.records().size(), 4u);
    if (sink.records().size() != 4) return;
    KC_CHECK_EQ(sink.records()[0].msg.cq, 0u);
    KC_CHECK_EQ(sink.records()[1].msg.cq, 1u);
    KC_CHECK_EQ(sink.records()[2].msg.cq, 2u);
    KC_CHECK_EQ(sink.records()[3].msg.cq, 0u);
    for (const auto& rec : sink.records()) KC_CHECK_EQ(rec.msg.from_python ? 1 : 0, 1);

    // the x move over A.raw(), built after B exists: same messages, same order, none lost, none duplicated
    run_x_move(A, 7, false);
    std::vector<std::string> got = shape(sink, 4);
    KC_CHECK_EQ(got == want ? 1 : 0, 1);
    KC_CHECK_EQ(got.size(), want.size());

    // a second move over B.raw() with its own StepCompress delivers to the same sink, after A's
    run_x_move(B, 8, false);
    const auto& r = sink.records();
    KC_CHECK_EQ(r.size(), 4 + 2 * want.size());
    if (r.size() == 4 + 2 * want.size()) {
        for (size_t i = 0; i < want.size(); i++) {
            const McuMsg& m = r[4 + want.size() + i].msg;
            KC_CHECK_EQ(m.from_python ? 1 : 0, 0);
            std::vector<int64_t> v = vlqs(m.bytes);
            KC_CHECK_EQ(v.size() >= 2 ? 1 : 0, 1);
            if (v.size() >= 2) KC_CHECK_EQ(v[1], 8);    // oid of B's stepper
        }
    }
    A.free_command_queue(a1);
    B.free_command_queue(b1);
    A.free_command_queue(a2);
}

KC_TEST(chelper_sinkqueue_ownership) {
    // the shim owns and frees every message it is given (also a batch of length 0); SinkQueue copies and never frees. Under the sanitizer
    // build (-DKC_SANITIZE=ON) a double free or a leak here fails the run.
    RecordingSink sink;
    {
        SinkQueue q(sink);
        command_queue* cq = q.alloc_command_queue();

        list_head msgs;
        list_init(&msgs);
        list_add_tail(&tagged('A')->node, &msgs);
        list_add_tail(&tagged('B')->node, &msgs);
        list_add_tail(&tagged('C')->node, &msgs);
        serialqueue_send_batch(q.raw(), cq, &msgs);
        KC_CHECK_EQ(list_empty(&msgs) ? 1 : 0, 1);      // taken over: the list is empty
        KC_CHECK_EQ(sink.records().size(), 3u);

        serialqueue_send_one(q.raw(), cq, tagged('D'));
        KC_CHECK_EQ(sink.records().size(), 4u);

        uint8_t buf[3] = {7, 8, 9};                     // serialqueue_send copies the caller's bytes
        serialqueue_send(q.raw(), cq, buf, 3, 5, 7, 9);
        KC_CHECK_EQ(sink.records().size(), 5u);
        KC_CHECK_EQ(buf[0] == 7 && buf[1] == 8 && buf[2] == 9 ? 1 : 0, 1);

        list_head empty;                                // two messages of length 0: dropped undelivered, and freed
        list_init(&empty);
        list_add_tail(&message_alloc()->node, &empty);
        list_add_tail(&message_alloc()->node, &empty);
        serialqueue_send_batch(q.raw(), cq, &empty);
        KC_CHECK_EQ(list_empty(&empty) ? 1 : 0, 1);
        KC_CHECK_EQ(sink.records().size(), 5u);

        q.free_command_queue(cq);
    }                                                   // the SinkQueue is destroyed here, after the shim freed everything
    const auto& r = sink.records();
    if (r.size() != 5) return;
    KC_CHECK_EQ(bs(r[0].msg.bytes), std::string(1, 'A'));
    KC_CHECK_EQ(bs(r[1].msg.bytes), std::string(1, 'B'));
    KC_CHECK_EQ(bs(r[2].msg.bytes), std::string(1, 'C'));
    KC_CHECK_EQ(bs(r[3].msg.bytes), std::string(1, 'D'));
    KC_CHECK_EQ(bs(r[4].msg.bytes), std::string("\x07\x08\x09"));
    for (int i = 0; i < 4; i++) KC_CHECK_EQ(r[static_cast<size_t>(i)].msg.from_python ? 1 : 0, 0);
    KC_CHECK_EQ(r[4].msg.from_python ? 1 : 0, 1);
    KC_CHECK_EQ(r[4].msg.cq, 0u);                       // the sink id of the queue q allocated
    KC_CHECK_EQ(r[4].msg.min_clock, 5ULL);
    KC_CHECK_EQ(r[4].msg.req_clock, 7ULL);
    KC_CHECK_EQ(r[4].msg.notify_id, 9ULL);
}

KC_TEST(chelper_input_shaper_passthrough) {
    RecordingSink bare, shaped;
    {
        SinkQueue q(bare);
        run_x_move(q, 7, false);
    }
    {
        SinkQueue q(shaped);
        run_x_move(q, 7, true);
    }
    std::vector<std::string> a = shape(bare), b = shape(shaped);
    KC_CHECK_EQ(a.size() >= 2 ? 1 : 0, 1);
    KC_CHECK_EQ(a == b ? 1 : 0, 1);
}

KC_TEST(chelper_trdispatch_trigger_reaches_sink) {
    RecordingSink sink;
    SinkQueue q(sink);
    command_queue* cq = q.alloc_command_queue();
    {
        TrDispatch td;
        TrDispatch::Mcu m = td.mcu_alloc(q.raw(), cq, 5, 30, 31, 32);   // oid 5; set_timeout, trigger and state message ids
        td.mcu_setup(m, 100, 1000, 500, 50);
        KC_CHECK_EQ(kc_shim_fastreader_count(q.raw()), 0u);
        td.start(2);
        KC_CHECK_EQ(kc_shim_fastreader_count(q.raw()), 1u);
        // the MCU reports trsync_state oid=5 can_trigger=0 trigger_reason=1 clock=0 (framed: 2 header bytes, 3 trailer bytes)
        uint8_t frame[10] = {0, 0, 32, 5, 0, 1, 0, 0, 0, 0x7e};
        fastreader* fr = reinterpret_cast<fastreader*>(m.raw);          // struct fastreader is the first member of trdispatch_mcu
        fr->func(fr, frame, 10);
        KC_CHECK_EQ(sink.records().size(), 1u);
        if (sink.records().size() == 1) {
            KC_CHECK_EQ(js(vlqs(sink.records()[0].msg.bytes)), std::string("31,5,2"));   // trsync_trigger oid=5 reason=2
            KC_CHECK_EQ(sink.records()[0].msg.from_python ? 1 : 0, 0);
        }
        td.stop();
        KC_CHECK_EQ(kc_shim_fastreader_count(q.raw()), 0u);
    }
    q.free_command_queue(cq);
}
