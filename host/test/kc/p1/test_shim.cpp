// SPDX-License-Identifier: GPL-3.0-only
// Task P1.12: the serialqueue/pyhelper shim (contract section 3.5, amendments 66 and 69), unit prefix shim_.
// Messages are built with the vendored message_alloc_and_encode and handed to the shim, which takes ownership; a recording sink function
// stands in for McuSink. The shim's counters and hook slots are process-global, so every test restores the hooks and reads the error
// counter as a delta.
#include "../kctest.h"
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

extern "C" {
#include <kc_shim.h>
#include "list.h"
#include "msgblock.h"
#include "pyhelper.h"
#include "serialqueue.h"
}

namespace {

struct Seen {
    std::string bytes;
    uint64_t min_clock, req_clock, notify_id;
    int member;
    uint32_t cq;
};

struct Rig {
    std::vector<Seen> seen;
    std::vector<std::string> events;     // "m:<bytes>" per delivered message and "boundary" per boundary call, in call order
    int boundary_calls = 0;
    serialqueue* sq = nullptr;
    command_queue* cq = nullptr;

    static void sink(void* user, serialqueue*, command_queue* q, const queue_message* qm, int member) {
        Rig* r = static_cast<Rig*>(user);
        Seen s;
        s.bytes.assign(reinterpret_cast<const char*>(qm->msg), static_cast<size_t>(qm->len));
        s.min_clock = qm->min_clock;
        s.req_clock = qm->req_clock;
        s.notify_id = qm->notify_id;
        s.member = member;
        s.cq = kc_shim_cq_id(q);
        r->events.push_back("m:" + s.bytes);
        r->seen.push_back(s);
    }
    static void boundary(void* user) {
        Rig* r = static_cast<Rig*>(user);
        r->boundary_calls++;
        r->events.push_back("boundary");
    }

    Rig() {
        kc_shim_reset_ids();
        sq = kc_shim_sq_new(&Rig::sink, this);
        cq = serialqueue_alloc_commandqueue();
        kc_shim_batch_boundary_hook(&Rig::boundary, this);
    }
    ~Rig() {
        kc_shim_batch_boundary_hook(nullptr, nullptr);
        serialqueue_free_commandqueue(cq);
        kc_shim_sq_free(sq);
    }
};

// a message of one VLQ-encoded integer: encode_int of 0..95 is one byte equal to the value, so the byte is a readable tag
queue_message* tagged(uint32_t tag, uint64_t min_clock, uint64_t req_clock) {
    uint32_t v[1] = {tag};
    queue_message* qm = message_alloc_and_encode(v, 1);
    qm->min_clock = min_clock;
    qm->req_clock = req_clock;
    return qm;
}

queue_message* empty(uint64_t min_clock, uint64_t req_clock) {
    queue_message* qm = message_alloc();
    qm->min_clock = min_clock;
    qm->req_clock = req_clock;
    return qm;
}

}  // namespace

KC_TEST(shim_send_batch_clamps_min_clock) {
    Rig r;
    list_head msgs;
    list_init(&msgs);
    list_add_tail(&tagged('A', 0, 10000000000ULL)->node, &msgs);                  // far ahead: min = req - 2^31
    list_add_tail(&tagged('B', 0, 0x7fffffff00000000ULL)->node, &msgs);           // BACKGROUND_PRIORITY_CLOCK keeps min 0
    list_add_tail(&tagged('C', 0, 2147483648ULL)->node, &msgs);                   // 0 + 2^31 < req is false: keeps min 0
    list_add_tail(&tagged('D', 100, 2147483748ULL)->node, &msgs);                 // 100 + 2^31 == req: not less, keeps 100
    serialqueue_send_batch(r.sq, r.cq, &msgs);
    KC_CHECK_EQ(r.seen.size(), 4u);
    if (r.seen.size() != 4) return;
    KC_CHECK_EQ(r.seen[0].min_clock, 7852516352ULL);
    KC_CHECK_EQ(r.seen[0].req_clock, 10000000000ULL);
    KC_CHECK_EQ(r.seen[1].min_clock, 0ULL);
    KC_CHECK_EQ(r.seen[1].req_clock, 0x7fffffff00000000ULL);
    KC_CHECK_EQ(r.seen[2].min_clock, 0ULL);
    KC_CHECK_EQ(r.seen[3].min_clock, 100ULL);
    KC_CHECK_EQ(r.seen[0].member, 1);
}

KC_TEST(shim_empty_batch_not_delivered) {
    Rig r;
    list_head msgs;
    list_init(&msgs);
    list_add_tail(&empty(0, 5)->node, &msgs);
    list_add_tail(&empty(0, 6)->node, &msgs);
    serialqueue_send_batch(r.sq, r.cq, &msgs);
    KC_CHECK_EQ(r.seen.size(), 0u);
    KC_CHECK_EQ(r.boundary_calls, 0);
    KC_CHECK_EQ(list_empty(&msgs) ? 1 : 0, 1);   // the shim took the messages and freed them (a leak would show under the sanitizer build)
}

KC_TEST(shim_batch_order_and_boundary_hook) {
    Rig r;
    list_head first, second;
    list_init(&first);
    list_init(&second);
    list_add_tail(&tagged('A', 1, 2)->node, &first);
    list_add_tail(&tagged('B', 3, 4)->node, &first);
    list_add_tail(&tagged('C', 5, 6)->node, &second);
    serialqueue_send_batch(r.sq, r.cq, &first);
    serialqueue_send_batch(r.sq, r.cq, &second);
    const std::vector<std::string> want = {"m:A", "m:B", "boundary", "m:C", "boundary"};
    KC_CHECK_EQ(r.events, want);
    KC_CHECK_EQ(r.boundary_calls, 2);
    KC_CHECK_EQ(r.seen.size(), 3u);
    if (r.seen.size() != 3) return;
    for (const Seen& s : r.seen) KC_CHECK_EQ(s.member, 1);
    KC_CHECK_EQ(r.seen[1].min_clock, 3ULL);
    KC_CHECK_EQ(r.seen[1].req_clock, 4ULL);
    KC_CHECK_EQ(r.seen[0].cq, 0u);
}

KC_TEST(shim_send_one_is_a_clamped_batch_of_one) {
    Rig r;
    serialqueue_send_one(r.sq, r.cq, tagged('A', 0, 10000000000ULL));
    KC_CHECK_EQ(r.seen.size(), 1u);
    if (r.seen.size() != 1) return;
    KC_CHECK_EQ(r.seen[0].member, 1);
    KC_CHECK_EQ(r.seen[0].min_clock, 7852516352ULL);
    KC_CHECK_EQ(r.boundary_calls, 1);
}

KC_TEST(shim_send_is_not_batch) {
    Rig r;
    uint8_t bytes[3] = {7, 8, 9};
    serialqueue_send(r.sq, r.cq, bytes, 3, 5, 7, 9);
    KC_CHECK_EQ(r.seen.size(), 1u);
    if (r.seen.size() != 1) return;
    KC_CHECK_EQ(r.seen[0].bytes, std::string("\x07\x08\x09", 3));
    KC_CHECK_EQ(r.seen[0].min_clock, 5ULL);
    KC_CHECK_EQ(r.seen[0].req_clock, 7ULL);
    KC_CHECK_EQ(r.seen[0].notify_id, 9ULL);
    KC_CHECK_EQ(r.seen[0].member, 0);
    KC_CHECK_EQ(r.boundary_calls, 0);
}

KC_TEST(shim_send_python_keeps_unclamped_clocks) {
    Rig r;
    uint8_t bytes[3] = {1, 2, 3};
    serialqueue_send(r.sq, r.cq, bytes, 3, 0, 10000000000ULL, 0);    // the trsync_set_timeout shape of W1
    KC_CHECK_EQ(r.seen.size(), 1u);
    if (r.seen.size() != 1) return;
    KC_CHECK_EQ(r.seen[0].min_clock, 0ULL);
    KC_CHECK_EQ(r.seen[0].req_clock, 10000000000ULL);
    KC_CHECK_EQ(r.seen[0].member, 0);
}

KC_TEST(shim_ids_dense_and_reset) {
    kc_shim_reset_ids();
    command_queue* a = serialqueue_alloc_commandqueue();
    command_queue* b = serialqueue_alloc_commandqueue();
    command_queue* c = serialqueue_alloc_commandqueue();
    KC_CHECK_EQ(kc_shim_cq_id(a), 0u);
    KC_CHECK_EQ(kc_shim_cq_id(b), 1u);
    KC_CHECK_EQ(kc_shim_cq_id(c), 2u);
    kc_shim_reset_ids();
    command_queue* d = serialqueue_alloc_commandqueue();
    KC_CHECK_EQ(kc_shim_cq_id(d), 0u);
    uint32_t before = kc_shim_error_count();
    serialqueue_free_commandqueue(a);
    serialqueue_free_commandqueue(b);
    serialqueue_free_commandqueue(c);
    serialqueue_free_commandqueue(d);
    serialqueue_free_commandqueue(nullptr);
    KC_CHECK_EQ(kc_shim_error_count(), before);      // freeing a queue never reports "Memory leak"
}

namespace {
struct Lines {
    std::vector<std::string> v;
    static void hook(void* user, const char* line) { static_cast<Lines*>(user)->v.push_back(line); }
    Lines() { kc_shim_set_log_hook(&Lines::hook, this); }
    ~Lines() { kc_shim_set_log_hook(nullptr, nullptr); }
};
}  // namespace

KC_TEST(shim_errorf_hook_and_count) {
    Lines l;
    uint32_t n0 = kc_shim_error_count();
    errorf("x %d", 5);
    KC_CHECK_EQ(l.v.size(), 1u);
    if (l.v.size() != 1) return;
    KC_CHECK_EQ(l.v[0], std::string("x 5"));
    KC_CHECK_EQ(kc_shim_error_count(), n0 + 1);

    const std::string big(600, 'z');
    errorf("%s", big.c_str());
    KC_CHECK_EQ(l.v.size(), 2u);
    if (l.v.size() != 2) return;
    KC_CHECK_EQ(l.v[1].size(), 511u);
    KC_CHECK_EQ(l.v[1], big.substr(0, 511));
    KC_CHECK_EQ(kc_shim_error_count(), n0 + 2);

    errno = ENOENT;
    char where[] = "w";
    report_errno(where, 7);
    KC_CHECK_EQ(l.v.size(), 3u);
    if (l.v.size() != 3) return;
    KC_CHECK_EQ(l.v[2], std::string("Got error 7 in w: (2)No such file or directory"));
    KC_CHECK_EQ(kc_shim_error_count(), n0 + 3);
}

KC_TEST(shim_clock_est_roundtrip) {
    Rig r;
    serialqueue_set_clock_est(r.sq, 168000000.0, 1.5, 12, 34);
    clock_estimate ce;
    std::memset(&ce, 0xff, sizeof ce);
    serialqueue_get_clock_est(r.sq, &ce);
    KC_CHECK_BITS_EQ(ce.est_freq, 168000000.0);
    KC_CHECK_BITS_EQ(ce.conv_time, 1.5);
    KC_CHECK_EQ(ce.conv_clock, 12ULL);
    KC_CHECK_EQ(ce.last_clock, 34ULL);
}

KC_TEST(shim_fastreader_add_remove) {
    Rig r;
    fastreader a, b;
    std::memset(&a, 0, sizeof a);
    std::memset(&b, 0, sizeof b);
    KC_CHECK_EQ(kc_shim_fastreader_count(r.sq), 0u);
    serialqueue_add_fastreader(r.sq, &a);
    KC_CHECK_EQ(kc_shim_fastreader_count(r.sq), 1u);
    serialqueue_add_fastreader(r.sq, &b);
    KC_CHECK_EQ(kc_shim_fastreader_count(r.sq), 2u);
    serialqueue_rm_fastreader(r.sq, &a);
    KC_CHECK_EQ(kc_shim_fastreader_count(r.sq), 1u);
    serialqueue_rm_fastreader(r.sq, &a);              // already removed: no crash, no change
    KC_CHECK_EQ(kc_shim_fastreader_count(r.sq), 1u);
    serialqueue_rm_fastreader(r.sq, &b);
    KC_CHECK_EQ(kc_shim_fastreader_count(r.sq), 0u);
    serialqueue_rm_fastreader(r.sq, &b);
    KC_CHECK_EQ(kc_shim_fastreader_count(r.sq), 0u);
}
