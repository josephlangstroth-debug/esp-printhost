// SPDX-License-Identifier: GPL-3.0-only
// The chelper facade of stage 2 (contract section 3.5): thin RAII wrappers over the vendored Klipper chelper C code (trapq, stepcompress,
// itersolve kinematics, steppersync, trdispatch), with the argument types of klippy/chelper/__init__.py, plus SinkQueue, which adapts the
// serialqueue shim's per-message callback to McuSink. Only opaque forward declarations of the vendored structs appear here; chelper.cpp
// includes the vendored headers inside extern "C".
//
// Single-threaded: the shim has process-global hook slots and SinkQueue keeps process-global state (amendment 66). Destruction order is the
// caller's job: a kinematics object references its trapq and stepcompress (free it first), a StepperSync and a trdispatch reference the
// SinkQueue's queue and the stepcompress objects.
#pragma once
#include <ph/kc/mcu_msg.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct trapq;
struct stepcompress;
struct steppersync;
struct stepper_kinematics;
struct trdispatch;
struct trdispatch_mcu;
struct serialqueue;
struct command_queue;
struct queue_message;

namespace ph::kc::chelper {

struct PullMove { double print_time, move_t, start_v, accel, start_x, start_y, start_z, x_r, y_r, z_r; };
struct PullHistorySteps { uint64_t first_clock, last_clock; int64_t start_position; int step_count, interval, add; };

// errorf text of the vendored code goes to f (an empty function restores the default, stderr); error_count() is the number of errorf calls of
// the process, never reset: read it as a delta (a nonzero delta after a replay is a failure unless the caller expects it)
void set_error_hook(std::function<void(const std::string&)> f);
uint32_t error_count();

// Adapts the shim's per-message callback to McuSink. It creates its queue with kc_shim_sq_new, converts every queue_message to a McuMsg
// (bytes and clocks copied, notify_id, cq, from_python = !is_batch_member) and hands it on: the members of one serialqueue_send_batch are
// collected and delivered by one McuSink::send_batch at the boundary hook (their cq is the shim's own queue id, kc_shim_cq_id: the vendored
// steppersync_alloc calls serialqueue_alloc_commandqueue() directly, so that numbering is unrelated to the sink's and nothing compares them);
// any other message (serialqueue_send) goes to McuSink::send with the sink id that alloc_command_queue() returned for its command_queue*.
// Several SinkQueues may be alive over one McuSink: the shim has one process-global boundary slot, so the thunk, the current-owner pointer
// and the command_queue*-to-sink-id map are process-global (amendment 66).
//
// OWNERSHIP: the shim takes over every message passed to serialqueue_send_batch / serialqueue_send_one and frees it after the sink callback
// (also a batch of total length 0, which it drops undelivered). SinkQueue copies what it needs inside the callback and never frees, keeps
// or reads a queue_message afterwards, and its destructor frees only the queue it created (a second free of a handed-over message would be
// a double free). The caller must not touch a message after handing it to the shim.
class SinkQueue {
public:
    explicit SinkQueue(McuSink& s);
    ~SinkQueue();
    SinkQueue(const SinkQueue&) = delete;
    SinkQueue& operator=(const SinkQueue&) = delete;
    ::serialqueue* raw();
    ::command_queue* alloc_command_queue();            // shim queue plus McuSink::alloc_command_queue(); the pair is remembered process-wide
    void free_command_queue(::command_queue*);         // forgets the pair and frees the shim queue

private:
    static void on_message(void* user, ::serialqueue* sq, ::command_queue* cq, const ::queue_message* qm, int is_batch_member);
    static void on_boundary(void* user);
    McuSink& sink_;
    ::serialqueue* sq_;
    std::vector<McuMsg> pending_;                      // batch members waiting for the boundary hook
    uint32_t pending_cq_ = 0;
};

class Trapq {                                          // non-copyable, movable; frees in the destructor
public:
    Trapq();
    ~Trapq();
    Trapq(const Trapq&) = delete;
    Trapq& operator=(const Trapq&) = delete;
    Trapq(Trapq&& o) noexcept;
    Trapq& operator=(Trapq&& o) noexcept;
    ::trapq* raw();
    void append(double print_time, double accel_t, double cruise_t, double decel_t, double start_x, double start_y, double start_z,
                double axes_r_x, double axes_r_y, double axes_r_z, double start_v, double cruise_v, double accel);
    void finalize_moves(double print_time, double clear_history_time);
    void set_position(double print_time, double x, double y, double z);
    int extract_old(PullMove* p, int max, double start_time, double end_time);

private:
    ::trapq* p_;
};

class StepCompress {                                   // non-copyable, non-movable (the address is what StepperSync and the kinematics keep)
public:
    explicit StepCompress(uint32_t oid);
    ~StepCompress();
    StepCompress(const StepCompress&) = delete;
    StepCompress& operator=(const StepCompress&) = delete;
    ::stepcompress* raw();
    void fill(uint32_t max_error, int32_t queue_step_msgtag, int32_t set_next_step_dir_msgtag);
    void set_invert_sdir(uint32_t invert_sdir);
    int reset(uint64_t last_step_clock);
    int set_last_position(uint64_t clock, int64_t last_position);
    int64_t find_past_position(uint64_t clock);
    int queue_msg(const uint32_t* data, int len);
    int queue_mq_msg(uint64_t req_clock, const uint32_t* data, int len);
    int extract_old(PullHistorySteps* p, int max, uint64_t start_clock, uint64_t end_clock);

private:
    ::stepcompress* p_;
};

class StepperKinematics {                              // move-only
public:
    static StepperKinematics cartesian(char axis);     // cartesian_stepper_alloc
    static StepperKinematics extruder();               // extruder_stepper_alloc, freed with extruder_stepper_free
    static StepperKinematics input_shaper();           // input_shaper_alloc
    StepperKinematics(StepperKinematics&&) noexcept;
    ~StepperKinematics();
    StepperKinematics(const StepperKinematics&) = delete;
    StepperKinematics& operator=(const StepperKinematics&) = delete;
    StepperKinematics& operator=(StepperKinematics&&) = delete;
    ::stepper_kinematics* raw();
    void set_trapq(Trapq* tq);
    void set_stepcompress(StepCompress* sc, double step_dist);
    int32_t generate_steps(double flush_time);
    double check_active(double flush_time);
    int32_t is_active_axis(char axis);
    double calc_position_from_coord(double x, double y, double z);
    void set_position(double x, double y, double z);
    double commanded_pos();
    void set_pressure_advance(double print_time, double pressure_advance, double smooth_time);   // extruder only
    int set_sk(StepperKinematics& orig);               // input shaper only: orig must outlive this object
    int set_shaper_params(char axis, int n, const double* a, const double* t);
    double step_generation_window();

private:
    enum class Kind { Plain, Extruder };
    StepperKinematics(::stepper_kinematics* p, Kind k) : p_(p), kind_(k) {}
    ::stepper_kinematics* p_;
    Kind kind_;
};

class StepperSync {
public:
    StepperSync(::serialqueue* sq, const std::vector<StepCompress*>& scs, int move_num);
    ~StepperSync();
    StepperSync(const StepperSync&) = delete;
    StepperSync& operator=(const StepperSync&) = delete;
    void set_time(double time_offset, double mcu_freq);
    int flush(uint64_t move_clock, uint64_t clear_history_clock);

private:
    ::steppersync* p_;
};

class TrDispatch {
public:
    TrDispatch();
    ~TrDispatch();                                     // frees the trdispatch_mcu objects too (the Python wrapper leaks them); stop() first if active
    TrDispatch(const TrDispatch&) = delete;
    TrDispatch& operator=(const TrDispatch&) = delete;
    struct Mcu { ::trdispatch_mcu* raw; };
    Mcu mcu_alloc(::serialqueue* sq, ::command_queue* cq, uint32_t trsync_oid, uint32_t set_timeout_msgtag, uint32_t trigger_msgtag,
                  uint32_t state_msgtag);
    void mcu_setup(Mcu m, uint64_t last_status_clock, uint64_t expire_clock, uint64_t expire_ticks, uint64_t min_extend_ticks);
    void start(uint32_t dispatch_reason);
    void stop();

private:
    ::trdispatch* p_;
    std::vector<::trdispatch_mcu*> mcus_;
};

}  // namespace ph::kc::chelper

// The tape seam (contract 4.5, plan 3; wrt): the process-global slot of the TapeLog that the facade rows go to, like the shim's hook slots (single-threaded,
// P1C amendment 66). A facade call with no installed log writes nothing, so G2 and every plan 1 test run unchanged. Defined in chelper.cpp (Changes 23).
namespace ph::kc::chan { class TapeLog; }
namespace ph::kc::chelper { void set_tape_log(chan::TapeLog* log); chan::TapeLog* tape_log(); }
