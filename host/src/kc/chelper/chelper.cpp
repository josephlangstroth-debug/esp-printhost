// SPDX-License-Identifier: GPL-3.0-only
// The chelper facade (contract section 3.5, amendment 66): RAII wrappers over the vendored Klipper chelper C code and SinkQueue.
// Argument types follow klippy/chelper/__init__.py of the pinned Klipper tree.
#include <ph/kc/chelper.h>
#include <ph/kc/chan_t.h>

#include <cstddef>
#include <cstdlib>
#include <new>
#include <map>
#include <stdexcept>
#include <utility>

extern "C" {
#include <kc_shim.h>
#include "itersolve.h"
#include "msgblock.h"
#include "serialqueue.h"
#include "stepcompress.h"
#include "trapq.h"

// the kinematics and trdispatch files have no header in the vendored set (klippy declares them through cffi)
struct stepper_kinematics* cartesian_stepper_alloc(char axis);
struct stepper_kinematics* extruder_stepper_alloc(void);
void extruder_stepper_free(struct stepper_kinematics* sk);
void extruder_set_pressure_advance(struct stepper_kinematics* sk, double print_time, double pressure_advance, double smooth_time);
struct stepper_kinematics* input_shaper_alloc(void);
int input_shaper_set_sk(struct stepper_kinematics* sk, struct stepper_kinematics* orig_sk);
int input_shaper_set_shaper_params(struct stepper_kinematics* sk, char axis, int n, double a[], double t[]);
double input_shaper_get_step_generation_window(struct stepper_kinematics* sk);
struct trdispatch* trdispatch_alloc(void);
struct trdispatch_mcu* trdispatch_mcu_alloc(struct trdispatch* td, struct serialqueue* sq, struct command_queue* cq, uint32_t trsync_oid,
                                            uint32_t set_timeout_msgtag, uint32_t trigger_msgtag, uint32_t state_msgtag);
void trdispatch_mcu_setup(struct trdispatch_mcu* tdm, uint64_t last_status_clock, uint64_t expire_clock, uint64_t expire_ticks,
                          uint64_t min_extend_ticks);
void trdispatch_start(struct trdispatch* td, uint32_t dispatch_reason);
void trdispatch_stop(struct trdispatch* td);
}

namespace ph::kc::chelper {

// ---------------------------------------------------------------- error hook

namespace {
std::function<void(const std::string&)> g_error_hook;
void error_thunk(void*, const char* line) {
    if (g_error_hook) g_error_hook(line);
}
}  // namespace

void set_error_hook(std::function<void(const std::string&)> f) {
    g_error_hook = std::move(f);
    if (g_error_hook) kc_shim_set_log_hook(&error_thunk, nullptr);
    else kc_shim_set_log_hook(nullptr, nullptr);
}

uint32_t error_count() { return kc_shim_error_count(); }

// ---------------------------------------------------------------- the tape seam

// contract 4.5, Changes 23: one pointer, null until a Printer with an enabled tape (or a seam test) installs its log. Every facade method below calls
// the C function first and then writes its row (the point where Klipper's Python makes the call, after the C call returns), with one Arg per C argument
// in the C order of replay.cpp; the frees are never logged. TapeLog itself drops a call while it is muted.
namespace {
chan::TapeLog* g_tape_log = nullptr;

// the installed log when it is begun, else null (no log, or a log that is not enabled, writes nothing)
chan::TapeLog* live() { return g_tape_log && g_tape_log->enabled() ? g_tape_log : nullptr; }

using Arg = chan::TapeLog::Arg;
}  // namespace

void set_tape_log(chan::TapeLog* log) { g_tape_log = log; }

chan::TapeLog* tape_log() { return g_tape_log; }

// ---------------------------------------------------------------- SinkQueue

namespace {
// process-global pieces (amendment 66): one boundary thunk for the shim's single slot, the SinkQueue whose batch member arrived last, and
// the command_queue* -> sink id map shared by all SinkQueues
SinkQueue* g_owner = nullptr;
int g_live = 0;
std::map<const ::command_queue*, uint32_t> g_cq_ids;
}  // namespace

SinkQueue::SinkQueue(McuSink& s) : sink_(s), sq_(kc_shim_sq_new(&SinkQueue::on_message, this)) {
    if (g_live++ == 0) kc_shim_batch_boundary_hook(&SinkQueue::on_boundary, nullptr);
}

SinkQueue::~SinkQueue() {
    if (g_owner == this) g_owner = nullptr;
    if (--g_live == 0) kc_shim_batch_boundary_hook(nullptr, nullptr);
    kc_shim_sq_free(sq_);
}

::serialqueue* SinkQueue::raw() { return sq_; }

::command_queue* SinkQueue::alloc_command_queue() {
    ::command_queue* cq = serialqueue_alloc_commandqueue();
    g_cq_ids[cq] = sink_.alloc_command_queue();
    if (auto* t = live()) {
        try {
            t->call_new("serialqueue_alloc_commandqueue", {}, "command_queue", cq);   // the label is global across serialqueues (contract 4.5)
        } catch (...) {   // kc: rethrows FiberKilled (the handler ends in throw;)
            free_command_queue(cq);
            throw;
        }
    }
    return cq;
}

void SinkQueue::free_command_queue(::command_queue* cq) {
    g_cq_ids.erase(cq);
    serialqueue_free_commandqueue(cq);
}

// Copies the message; the shim frees qm when this returns.
void SinkQueue::on_message(void* user, ::serialqueue*, ::command_queue* cq, const ::queue_message* qm, int is_batch_member) {
    SinkQueue* self = static_cast<SinkQueue*>(user);
    McuMsg m;
    m.min_clock = qm->min_clock;
    m.req_clock = qm->req_clock;
    m.notify_id = qm->notify_id;
    m.bytes.assign(qm->msg, qm->msg + qm->len);
    m.from_python = !is_batch_member;
    if (is_batch_member) {
        m.cq = kc_shim_cq_id(cq);
        self->pending_cq_ = m.cq;
        self->pending_.push_back(std::move(m));
        g_owner = self;
    } else {
        // a queue that did not come from alloc_command_queue (steppersync's own) keeps the shim's id
        auto it = g_cq_ids.find(cq);
        m.cq = it != g_cq_ids.end() ? it->second : kc_shim_cq_id(cq);
        self->sink_.send(m);
    }
}

// After the last message of a serialqueue_send_batch: deliver what the queue that received it has collected
void SinkQueue::on_boundary(void*) {
    SinkQueue* q = g_owner;
    g_owner = nullptr;
    if (!q || q->pending_.empty()) return;
    std::vector<McuMsg> msgs;
    msgs.swap(q->pending_);
    q->sink_.send_batch(q->pending_cq_, msgs.data(), msgs.size());
}

// ---------------------------------------------------------------- Trapq

// The vendored kin_extruder.c:103 (pa_range_integrate) can walk back from the head sentinel onto the trapq's own list root, treated as a
// struct move whose fields lie in the sizeof(struct move) bytes in front of the trapq (a read real Klipper has too). The Trapq therefore owns
// a block with a zeroed pad in front of the struct, so that read always sees zeros (defined, the same on every libc, heap history cannot
// reach a step). trapq_alloc/trapq_free are replaced by the same steps on that block; the vendored C is unchanged.
namespace {
constexpr size_t kTrapqPad = (sizeof(::move) + 15) & ~static_cast<size_t>(15);

::trapq* padded_trapq_alloc() {
    void* block = std::calloc(1, kTrapqPad + sizeof(::trapq));
    if (!block) throw std::bad_alloc();
    ::trapq* tq = reinterpret_cast<::trapq*>(static_cast<char*>(block) + kTrapqPad);
    list_init(&tq->moves);
    list_init(&tq->history);
    ::move* head_sentinel = move_alloc();
    ::move* tail_sentinel = move_alloc();
    if (!head_sentinel || !tail_sentinel) throw std::bad_alloc();
    tail_sentinel->print_time = tail_sentinel->move_t = 9999999999999999.9;   // NEVER_TIME of trapq.c
    list_add_head(&head_sentinel->node, &tq->moves);
    list_add_tail(&tail_sentinel->node, &tq->moves);
    return tq;
}

void free_move_list(::list_head* h) {
    while (!list_empty(h)) {
        ::list_node* n = h->root.next;
        list_del(n);
        std::free(reinterpret_cast<char*>(n) - offsetof(::move, node));
    }
}

void padded_trapq_free(::trapq* tq) {
    free_move_list(&tq->moves);
    free_move_list(&tq->history);
    std::free(reinterpret_cast<char*>(tq) - kTrapqPad);
}
}  // namespace

Trapq::Trapq() : p_(padded_trapq_alloc()) {
    if (auto* t = live()) {
        try {
            t->call_new("trapq_alloc", {}, "trapq", p_);
        } catch (...) {   // kc: rethrows FiberKilled (the handler ends in throw;)
            padded_trapq_free(p_);                     // the destructor does not run when the constructor throws
            throw;
        }
    }
}
Trapq::~Trapq() {
    if (p_) padded_trapq_free(p_);
}
Trapq::Trapq(Trapq&& o) noexcept : p_(o.p_) { o.p_ = nullptr; }
Trapq& Trapq::operator=(Trapq&& o) noexcept {
    if (this != &o) {
        if (p_) padded_trapq_free(p_);
        p_ = o.p_;
        o.p_ = nullptr;
    }
    return *this;
}
::trapq* Trapq::raw() { return p_; }

void Trapq::append(double print_time, double accel_t, double cruise_t, double decel_t, double start_x, double start_y, double start_z,
                   double axes_r_x, double axes_r_y, double axes_r_z, double start_v, double cruise_v, double accel) {
    trapq_append(p_, print_time, accel_t, cruise_t, decel_t, start_x, start_y, start_z, axes_r_x, axes_r_y, axes_r_z, start_v, cruise_v, accel);
    if (auto* t = live())
        t->call("trapq_append", {Arg::h("trapq", p_), Arg::d(print_time), Arg::d(accel_t), Arg::d(cruise_t), Arg::d(decel_t), Arg::d(start_x),
                                 Arg::d(start_y), Arg::d(start_z), Arg::d(axes_r_x), Arg::d(axes_r_y), Arg::d(axes_r_z), Arg::d(start_v),
                                 Arg::d(cruise_v), Arg::d(accel)});
}
void Trapq::finalize_moves(double print_time, double clear_history_time) {
    trapq_finalize_moves(p_, print_time, clear_history_time);
    if (auto* t = live()) t->call("trapq_finalize_moves", {Arg::h("trapq", p_), Arg::d(print_time), Arg::d(clear_history_time)});
}
void Trapq::set_position(double print_time, double x, double y, double z) {
    trapq_set_position(p_, print_time, x, y, z);
    if (auto* t = live()) t->call("trapq_set_position", {Arg::h("trapq", p_), Arg::d(print_time), Arg::d(x), Arg::d(y), Arg::d(z)});
}

// the output array is {"buf":max} followed by max (5.2); a max of 0 or less makes no C call and returns 0, but is still the caller's call
int Trapq::extract_old(PullMove* p, int max, double start_time, double end_time) {
    int n = 0;
    if (max > 0) {
        std::vector<::pull_move> tmp(static_cast<size_t>(max));
        n = trapq_extract_old(p_, tmp.data(), max, start_time, end_time);
        for (int i = 0; i < n; i++) {
            const ::pull_move& s = tmp[static_cast<size_t>(i)];
            p[i] = PullMove{s.print_time, s.move_t, s.start_v, s.accel, s.start_x, s.start_y, s.start_z, s.x_r, s.y_r, s.z_r};
        }
    }
    if (auto* t = live())
        t->call_i("trapq_extract_old", {Arg::h("trapq", p_), Arg::buf(max > 0 ? static_cast<size_t>(max) : 0), Arg::i(max), Arg::d(start_time),
                                        Arg::d(end_time)}, n);
    return n;
}

// ---------------------------------------------------------------- StepCompress

StepCompress::StepCompress(uint32_t oid) : p_(stepcompress_alloc(oid)) {
    if (auto* t = live()) {
        try {
            t->call_new("stepcompress_alloc", {Arg::u(oid)}, "stepcompress", p_);
        } catch (...) {   // kc: rethrows FiberKilled (the handler ends in throw;)
            stepcompress_free(p_);                     // the destructor does not run when the constructor throws
            throw;
        }
    }
}
StepCompress::~StepCompress() { stepcompress_free(p_); }
::stepcompress* StepCompress::raw() { return p_; }

void StepCompress::fill(uint32_t max_error, int32_t queue_step_msgtag, int32_t set_next_step_dir_msgtag) {
    stepcompress_fill(p_, max_error, queue_step_msgtag, set_next_step_dir_msgtag);
    if (auto* t = live())
        t->call("stepcompress_fill", {Arg::h("stepcompress", p_), Arg::u(max_error), Arg::i(queue_step_msgtag), Arg::i(set_next_step_dir_msgtag)});
}
void StepCompress::set_invert_sdir(uint32_t invert_sdir) {
    stepcompress_set_invert_sdir(p_, invert_sdir);
    if (auto* t = live()) t->call("stepcompress_set_invert_sdir", {Arg::h("stepcompress", p_), Arg::u(invert_sdir)});
}
int StepCompress::reset(uint64_t last_step_clock) {
    int r = stepcompress_reset(p_, last_step_clock);
    if (auto* t = live()) t->call_i("stepcompress_reset", {Arg::h("stepcompress", p_), Arg::u(last_step_clock)}, r);
    return r;
}
int StepCompress::set_last_position(uint64_t clock, int64_t last_position) {
    int r = stepcompress_set_last_position(p_, clock, last_position);
    if (auto* t = live()) t->call_i("stepcompress_set_last_position", {Arg::h("stepcompress", p_), Arg::u(clock), Arg::i(last_position)}, r);
    return r;
}
int64_t StepCompress::find_past_position(uint64_t clock) {
    int64_t r = stepcompress_find_past_position(p_, clock);
    if (auto* t = live()) t->call_i("stepcompress_find_past_position", {Arg::h("stepcompress", p_), Arg::u(clock)}, r);
    return r;
}
// the C functions take a non-const word array and only read it
int StepCompress::queue_msg(const uint32_t* data, int len) {
    int r = stepcompress_queue_msg(p_, const_cast<uint32_t*>(data), len);
    if (auto* t = live())
        t->call_i("stepcompress_queue_msg", {Arg::h("stepcompress", p_), Arg::u32s(data, len > 0 ? static_cast<size_t>(len) : 0), Arg::i(len)}, r);
    return r;
}
int StepCompress::queue_mq_msg(uint64_t req_clock, const uint32_t* data, int len) {
    int r = stepcompress_queue_mq_msg(p_, req_clock, const_cast<uint32_t*>(data), len);
    if (auto* t = live())
        t->call_i("stepcompress_queue_mq_msg",
                  {Arg::h("stepcompress", p_), Arg::u(req_clock), Arg::u32s(data, len > 0 ? static_cast<size_t>(len) : 0), Arg::i(len)}, r);
    return r;
}

// the output array is {"buf":max} followed by max, as in Trapq::extract_old
int StepCompress::extract_old(PullHistorySteps* p, int max, uint64_t start_clock, uint64_t end_clock) {
    int n = 0;
    if (max > 0) {
        std::vector<::pull_history_steps> tmp(static_cast<size_t>(max));
        n = stepcompress_extract_old(p_, tmp.data(), max, start_clock, end_clock);
        for (int i = 0; i < n; i++) {
            const ::pull_history_steps& s = tmp[static_cast<size_t>(i)];
            p[i] = PullHistorySteps{s.first_clock, s.last_clock, s.start_position, s.step_count, s.interval, s.add};
        }
    }
    if (auto* t = live())
        t->call_i("stepcompress_extract_old", {Arg::h("stepcompress", p_), Arg::buf(max > 0 ? static_cast<size_t>(max) : 0), Arg::i(max),
                                               Arg::u(start_clock), Arg::u(end_clock)}, n);
    return n;
}

// ---------------------------------------------------------------- StepperKinematics

// each allocator writes its row inside the static function, once the object owns the pointer (a throwing row then frees it in the destructor)
StepperKinematics StepperKinematics::cartesian(char axis) {
    StepperKinematics sk(cartesian_stepper_alloc(axis), Kind::Plain);
    if (auto* t = live()) t->call_new("cartesian_stepper_alloc", {Arg::ch(axis)}, "stepper_kinematics", sk.p_);
    return sk;
}
StepperKinematics StepperKinematics::extruder() {
    StepperKinematics sk(extruder_stepper_alloc(), Kind::Extruder);
    if (auto* t = live()) t->call_new("extruder_stepper_alloc", {}, "stepper_kinematics", sk.p_);
    return sk;
}
StepperKinematics StepperKinematics::input_shaper() {
    StepperKinematics sk(input_shaper_alloc(), Kind::Plain);
    if (auto* t = live()) t->call_new("input_shaper_alloc", {}, "stepper_kinematics", sk.p_);
    return sk;
}

StepperKinematics::StepperKinematics(StepperKinematics&& o) noexcept : p_(o.p_), kind_(o.kind_) { o.p_ = nullptr; }
StepperKinematics::~StepperKinematics() {
    if (!p_) return;
    if (kind_ == Kind::Extruder) extruder_stepper_free(p_);
    else std::free(p_);                                // cartesian and input shaper objects are plain malloc blocks (klippy: ffi.gc(sk, free))
}
::stepper_kinematics* StepperKinematics::raw() { return p_; }

// a null trapq or stepcompress is a null argument (TAPE/m01 row 36)
void StepperKinematics::set_trapq(Trapq* tq) {
    ::trapq* raw_tq = tq ? tq->raw() : nullptr;
    itersolve_set_trapq(p_, raw_tq);
    if (auto* t = live()) t->call("itersolve_set_trapq", {Arg::h("stepper_kinematics", p_), Arg::h("trapq", raw_tq)});
}
void StepperKinematics::set_stepcompress(StepCompress* sc, double step_dist) {
    ::stepcompress* raw_sc = sc ? sc->raw() : nullptr;
    itersolve_set_stepcompress(p_, raw_sc, step_dist);
    if (auto* t = live())
        t->call("itersolve_set_stepcompress", {Arg::h("stepper_kinematics", p_), Arg::h("stepcompress", raw_sc), Arg::d(step_dist)});
}
int32_t StepperKinematics::generate_steps(double flush_time) {
    int32_t r = itersolve_generate_steps(p_, flush_time);
    if (auto* t = live()) t->call_i("itersolve_generate_steps", {Arg::h("stepper_kinematics", p_), Arg::d(flush_time)}, r);
    return r;
}
double StepperKinematics::check_active(double flush_time) {
    double r = itersolve_check_active(p_, flush_time);
    if (auto* t = live()) t->call_d("itersolve_check_active", {Arg::h("stepper_kinematics", p_), Arg::d(flush_time)}, r);
    return r;
}
int32_t StepperKinematics::is_active_axis(char axis) {
    int32_t r = itersolve_is_active_axis(p_, axis);
    if (auto* t = live()) t->call_i("itersolve_is_active_axis", {Arg::h("stepper_kinematics", p_), Arg::ch(axis)}, r);
    return r;
}
double StepperKinematics::calc_position_from_coord(double x, double y, double z) {
    double r = itersolve_calc_position_from_coord(p_, x, y, z);
    if (auto* t = live())
        t->call_d("itersolve_calc_position_from_coord", {Arg::h("stepper_kinematics", p_), Arg::d(x), Arg::d(y), Arg::d(z)}, r);
    return r;
}
void StepperKinematics::set_position(double x, double y, double z) {
    itersolve_set_position(p_, x, y, z);
    if (auto* t = live()) t->call("itersolve_set_position", {Arg::h("stepper_kinematics", p_), Arg::d(x), Arg::d(y), Arg::d(z)});
}
double StepperKinematics::commanded_pos() {
    double r = itersolve_get_commanded_pos(p_);
    if (auto* t = live()) t->call_d("itersolve_get_commanded_pos", {Arg::h("stepper_kinematics", p_)}, r);
    return r;
}
void StepperKinematics::set_pressure_advance(double print_time, double pressure_advance, double smooth_time) {
    extruder_set_pressure_advance(p_, print_time, pressure_advance, smooth_time);
    if (auto* t = live())
        t->call("extruder_set_pressure_advance",
                {Arg::h("stepper_kinematics", p_), Arg::d(print_time), Arg::d(pressure_advance), Arg::d(smooth_time)});
}
int StepperKinematics::set_sk(StepperKinematics& orig) {
    int r = input_shaper_set_sk(p_, orig.p_);
    if (auto* t = live()) t->call_i("input_shaper_set_sk", {Arg::h("stepper_kinematics", p_), Arg::h("stepper_kinematics", orig.p_)}, r);
    return r;
}
// the two arrays hold n reals each: JSON lists of n hex texts (an n of 0 or less is two empty lists)
int StepperKinematics::set_shaper_params(char axis, int n, const double* a, const double* t) {
    int r = input_shaper_set_shaper_params(p_, axis, n, const_cast<double*>(a), const_cast<double*>(t));
    if (auto* tl = live()) {
        const size_t len = n > 0 ? static_cast<size_t>(n) : 0;
        tl->call_i("input_shaper_set_shaper_params",
                   {Arg::h("stepper_kinematics", p_), Arg::ch(axis), Arg::i(n), Arg::dbls(a, len), Arg::dbls(t, len)}, r);
    }
    return r;
}
double StepperKinematics::step_generation_window() {
    double r = input_shaper_get_step_generation_window(p_);
    if (auto* t = live()) t->call_d("input_shaper_get_step_generation_window", {Arg::h("stepper_kinematics", p_)}, r);
    return r;
}

// ---------------------------------------------------------------- StepperSync

StepperSync::StepperSync(::serialqueue* sq, const std::vector<StepCompress*>& scs, int move_num) {
    std::vector<::stepcompress*> raw;
    raw.reserve(scs.size());
    for (StepCompress* sc : scs) raw.push_back(sc->raw());
    // The vendored steppersync_alloc copies the list with memcpy, whose second argument glibc declares non-null even for a length of 0 (the
    // rpi MCU of W1 has an empty list); cffi hands Klipper a valid pointer there, so an empty list gets a pointer to one null entry too.
    ::stepcompress* none[1] = {nullptr};
    p_ = steppersync_alloc(sq, raw.empty() ? none : raw.data(), static_cast<int>(raw.size()), move_num);   // copies the list
    if (auto* t = live()) {
        try {
            const std::vector<const void*> addrs(raw.begin(), raw.end());
            t->call_new("steppersync_alloc", {Arg::h("serialqueue", sq), Arg::handles("stepcompress", addrs.data(), addrs.size()),
                                              Arg::i(static_cast<int64_t>(raw.size())), Arg::i(move_num)},
                        "steppersync", p_);
        } catch (...) {   // kc: rethrows FiberKilled (the handler ends in throw;)
            steppersync_free(p_);                      // the destructor does not run when the constructor throws
            throw;
        }
    }
}
StepperSync::~StepperSync() { steppersync_free(p_); }
void StepperSync::set_time(double time_offset, double mcu_freq) {
    steppersync_set_time(p_, time_offset, mcu_freq);
    if (auto* t = live()) t->call("steppersync_set_time", {Arg::h("steppersync", p_), Arg::d(time_offset), Arg::d(mcu_freq)});
}
int StepperSync::flush(uint64_t move_clock, uint64_t clear_history_clock) {
    int r = steppersync_flush(p_, move_clock, clear_history_clock);
    if (auto* t = live()) t->call_i("steppersync_flush", {Arg::h("steppersync", p_), Arg::u(move_clock), Arg::u(clear_history_clock)}, r);
    return r;
}

// ---------------------------------------------------------------- TrDispatch

TrDispatch::TrDispatch() : p_(trdispatch_alloc()) {
    if (!p_) throw std::runtime_error("trdispatch_alloc failed");
    if (auto* t = live()) {
        try {
            t->call_new("trdispatch_alloc", {}, "trdispatch", p_);
        } catch (...) {   // kc: rethrows FiberKilled (the handler ends in throw;)
            std::free(p_);                             // the destructor does not run when the constructor throws
            throw;
        }
    }
}
TrDispatch::~TrDispatch() {
    for (::trdispatch_mcu* m : mcus_) std::free(m);
    std::free(p_);
}
TrDispatch::Mcu TrDispatch::mcu_alloc(::serialqueue* sq, ::command_queue* cq, uint32_t trsync_oid, uint32_t set_timeout_msgtag,
                                      uint32_t trigger_msgtag, uint32_t state_msgtag) {
    ::trdispatch_mcu* m = trdispatch_mcu_alloc(p_, sq, cq, trsync_oid, set_timeout_msgtag, trigger_msgtag, state_msgtag);
    mcus_.push_back(m);                                // owned (freed by the destructor) before the row, so a throwing row leaks nothing
    if (auto* t = live())
        t->call_new("trdispatch_mcu_alloc", {Arg::h("trdispatch", p_), Arg::h("serialqueue", sq), Arg::h("command_queue", cq), Arg::u(trsync_oid),
                                             Arg::u(set_timeout_msgtag), Arg::u(trigger_msgtag), Arg::u(state_msgtag)},
                    "trdispatch_mcu", m);
    return Mcu{m};
}
void TrDispatch::mcu_setup(Mcu m, uint64_t last_status_clock, uint64_t expire_clock, uint64_t expire_ticks, uint64_t min_extend_ticks) {
    trdispatch_mcu_setup(m.raw, last_status_clock, expire_clock, expire_ticks, min_extend_ticks);
    if (auto* t = live())
        t->call("trdispatch_mcu_setup", {Arg::h("trdispatch_mcu", m.raw), Arg::u(last_status_clock), Arg::u(expire_clock), Arg::u(expire_ticks),
                                         Arg::u(min_extend_ticks)});
}
void TrDispatch::start(uint32_t dispatch_reason) {
    trdispatch_start(p_, dispatch_reason);
    if (auto* t = live()) t->call("trdispatch_start", {Arg::h("trdispatch", p_), Arg::u(dispatch_reason)});
}
void TrDispatch::stop() {
    trdispatch_stop(p_);
    if (auto* t = live()) t->call("trdispatch_stop", {Arg::h("trdispatch", p_)});
}

}  // namespace ph::kc::chelper
