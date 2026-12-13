// SPDX-License-Identifier: GPL-3.0-only
// U.12 (contract 4.12): McuModel::register_stepqueue, register_flush_callback and flush_moves; unit prefix mcu_flush_. Values: mcu.py:960-980 (the flush),
// [c00] tape rows 114-115 (the vendored steppersync_flush takes the message of the lowest req_clock and, on equal clocks, the queue first in the list).
#include "../kctest.h"
#include "mcu_testenv.h"
#include <ph/kc/chelper.h>
#include <ph/kc/errors.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/printer.h>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

using namespace ph::kc;

namespace {

const int32_t kQueueStepTag = 22, kSetDirTag = 21;

// what the callbacks of a flush saw, in call order: "<name>:<print_time>,<clock>"
std::string seen_text(const char* name, double print_time, uint64_t clock) {
    return std::string(name) + ":" + std::to_string(print_time) + "," + std::to_string(clock);
}

// the records that one flush adds to the sink after the two queues have been given one message each
struct Flushed {
    std::string thrown;                 // what flush_moves threw, "" when nothing
    std::vector<std::string> bytes;     // hex of the payload of each added record
    bool none_from_python = true;       // every added record came from a step queue
    bool same_cq = true;                // every added record has the cq of the first
};

// The scene of mcu_flush_register_stepqueue_order: queues sc0 (oid 8) and sc1 (oid 11) declared before the fixture (the steppersync that connect builds
// holds their addresses and the fixture dies first), registered in the order given, then one distinct message on each and a flush at print time 1.0.
Flushed run_flush(bool sc0_first) {
    chelper::StepCompress sc0(8), sc1(11);
    sc0.fill(4200, kQueueStepTag, kSetDirTag);
    sc1.fill(4200, kQueueStepTag, kSetDirTag);
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    if (sc0_first) { m.register_stepqueue(&sc0); m.register_stepqueue(&sc1); }
    else { m.register_stepqueue(&sc1); m.register_stepqueue(&sc0); }
    f.connect();
    const size_t n0 = m.sink().records().size();
    const uint32_t a[3] = {1, 2, 3};
    const uint32_t b[3] = {4, 5, 6};
    sc0.queue_msg(a, 3);
    sc1.queue_msg(b, 3);
    Flushed out;
    out.thrown = what_of([&] { m.flush_moves(1.0, 0.5); });
    const auto& recs = m.sink().records();
    for (size_t i = n0; i < recs.size(); i++) {
        out.bytes.push_back(hex_bytes(recs[i].msg.bytes));
        if (recs[i].msg.from_python) out.none_from_python = false;
        if (recs[i].msg.cq != recs[n0].msg.cq) out.same_cq = false;
    }
    return out;
}

}  // namespace

KC_TEST(mcu_flush_callbacks_and_early_returns) {
    McuFixture f(kTwo, skr2_json(), linux_json());
    f.identify();
    McuModel& m = f.mcu();
    std::vector<std::string> seen;
    m.register_flush_callback([&seen](double t, uint64_t clock) { seen.push_back(seen_text("A", t, clock)); });
    m.register_flush_callback([&seen](double t, uint64_t clock) { seen.push_back(seen_text("B", t, clock)); });
    // no steppersync before connect: nothing is called (mcu.py:966-967)
    KC_CHECK_EQ(what_of([&] { m.flush_moves(1.0, 0.5); }), std::string());
    KC_CHECK_EQ(seen.size(), (size_t)0);
    f.connect();
    KC_CHECK_EQ(what_of([&] { m.flush_moves(1.0, 0.5); }), std::string());
    KC_CHECK_EQ(seen, (std::vector<std::string>{seen_text("A", 1.0, 168000000), seen_text("B", 1.0, 168000000)}));   // the clock of print_time, not the clear-history clock
    // a negative clock returns before any callback (mcu.py:970-971)
    seen.clear();
    KC_CHECK_EQ(what_of([&] { m.flush_moves(-0.5, -1.0); }), std::string());
    KC_CHECK_EQ(seen.size(), (size_t)0);
    // the secondary MCU: its own clock frequency
    McuModel& r = f.mcu("mcu rpi");
    std::vector<std::string> rpi_seen;
    r.register_flush_callback([&rpi_seen](double t, uint64_t clock) { rpi_seen.push_back(seen_text("R", t, clock)); });
    KC_CHECK_EQ(what_of([&] { r.flush_moves(1.0, 0.5); }), std::string());
    KC_CHECK_EQ(rpi_seen, (std::vector<std::string>{seen_text("R", 1.0, 50000000)}));
    KC_CHECK_EQ(seen.size(), (size_t)0);   // a callback belongs to its own MCU
}

KC_TEST(mcu_flush_register_stepqueue_order) {
    const Flushed one = run_flush(true);
    KC_CHECK_EQ(one.thrown, std::string());
    KC_CHECK_EQ(one.bytes, (std::vector<std::string>{"010203", "040506"}));
    CHECK(one.none_from_python);
    CHECK(one.same_cq);
    const Flushed twin = run_flush(false);
    KC_CHECK_EQ(twin.thrown, std::string());
    KC_CHECK_EQ(twin.bytes, (std::vector<std::string>{"040506", "010203"}));   // the registration order decides on equal clocks
    CHECK(twin.none_from_python);
    CHECK(twin.same_cq);
}
