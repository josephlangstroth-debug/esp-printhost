// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <ph/kc/chips.h>
#include <ph/kc/cmdenc.h>
#include <ph/kc/dictionary.h>
#include <ph/kc/endstop.h>
#include <ph/kc/config.h>
#include <ph/kc/chelper.h>
#include <ph/kc/mcu_msg.h>
#include <ph/kc/reactor.h>
namespace ph::kc {
class Printer; class McuModel; class McuStepper;      // McuStepper: units/stepper.h (motion)

class ClockFile {            // ClockSync (clocksync.py:13-57) and SecondarySync (:164-217), file-mode paths only
public:
    // Registers its timer through printer.register_timer: owner "ClockSync._get_clock_event" (main) or "SecondarySync._get_clock_event" (main != nullptr), wake NEVER
    // (old rows 16 and 26). `main` is the main clock of a secondary; the McuModel that is built over a ClockFile owns it (contract 4.12 below).
    ClockFile(Printer& printer, ClockFile* main);
    void connect_file(McuSink& sink, double mcu_freq, double eventtime);   // clock_est = (0, 0, freq); sink.set_clock_est(1e12, eventtime, 0, 0); secondary: clock_adj = (0, freq)
    // int(print_time * freq) (pynum::py_int); secondary: int((print_time - offset) * adjusted_freq). Before connect_file the main sync's freq is 1.0 (clocksync.py:19)
    // and a secondary's clock_adj is (0., 1.0) (clocksync.py:167), so its products are int(print_time) there; only McuModel::seconds_to_clock uses MCU._mcu_freq,
    // which is 0. until _mcu_identify (mcu.py:592, 806). No constructor reaches either before identify.
    int64_t print_time_to_clock(double print_time) const;
    double clock_to_print_time(int64_t clock) const;        // clock / freq (true division)
    double estimated_print_time(double eventtime) const;    // 0.0 in file mode for every MCU (mcu.py:672-675)
    double mcu_freq() const;
    [[noreturn]] void calibrate_clock(double print_time, double eventtime);   // NotPortedError("SecondarySync.calibrate_clock: plan 5"): dead code in batch (F1 0 item 7)
private:
    Printer& printer_;
    ClockFile* main_;                // the main clock of a secondary, null for the main sync; not owned
    double freq_ = 1.0;              // ClockSync.mcu_freq (clocksync.py:19)
    double adj_offset_ = 0.0;        // SecondarySync.clock_adj (clocksync.py:167)
    double adj_freq_ = 1.0;
    TimerPtr timer_;
};

class CommandWrapper {       // serialhdl.CommandWrapper (serialhdl.py:82-96)
public:
    // msgparser.lookup_command(msgformat): ProtocolError "mcu '<name>': Unknown command: <name>" or "mcu '<name>': Command format mismatch: <given> vs <dictionary>";
    // msgtag = msgid & 0xffffffff; cq defaults to the default queue
    CommandWrapper(McuModel& mcu, const std::string& msgformat, std::optional<uint32_t> cq = std::nullopt);
    // MessageFormat.encode (PyVlq, 64-bit exact) then McuSink::send with from_python = true, min_clock and req_clock as given (the pre-clamp values, P1C amendment 31)
    // and McuMsg::py_ints = the integer values as given (the M record's args of a py:true message, contract 4.2)
    void send(const std::vector<CmdValue>& data, uint64_t minclock = 0, uint64_t reqclock = 0);
    [[noreturn]] void send_wait_ack(const std::vector<CmdValue>& data, uint64_t minclock = 0, uint64_t reqclock = 0);   // NotPortedError("CommandWrapper.send_wait_ack: plan 5")
    uint32_t msgtag() const;
    uint32_t command_queue() const;
private:
    McuModel* mcu_;                  // not owned; the MCU outlives every wrapper it hands out
    const MsgDef* def_;              // an entry of the MCU's Dictionary
    uint32_t msgtag_;                // msgid & 0xffffffff
    uint32_t cq_;                    // the sink's queue ordinal
};
class QueryCommand {         // serialhdl.CommandQueryWrapper, file-output stub (SPEC 5.4.3): looks up BOTH formats like Klipper, sends nothing
public:
    QueryCommand(McuModel& mcu, const std::string& msgformat, const std::string& respformat, std::optional<int> oid = std::nullopt,
                 std::optional<uint32_t> cq = std::nullopt, bool is_async = false);
    [[noreturn]] void send(const std::vector<CmdValue>& data, uint64_t minclock = 0, uint64_t reqclock = 0);   // NotPortedError("QueryCommand.send: plan 5") (a file-mode query never returns, F1 0 item 6)
private:
    CommandWrapper cmd_;             // the looked-up request
    std::string response_;           // the first word of respformat: the name of the response to wait for
};

class McuModel : public Module, public PinChip {     // mcu.MCU; registry names "mcu" and "mcu <name>"; [mcu rpi] is a full instance (F1 5.7)
public:
    static constexpr const char* kLabel = "MCU";
    // MCU.__init__ (mcu.py:550-616). Reads: ph::cfg::load_mcu(config.raw(), pins().space()) does the tracked reads in Klipper's order and registers the chip (ph_cfg texts);
    // then `serial` and `max_stepper_error` are re-read with note_valid = false (load_mcu returns void; no tracker effect). Then: attach_chip, new_sink, the default
    // command queue is allocated FIRST (serialhdl.py:24), load_object(config, "error_mcu", ...) with by "MCU.__init__", and the six handlers are registered in this order with
    // owners MCU._firmware_restart, MCU._mcu_identify, MCU._connect, MCU._shutdown, MCU._disconnect, MCU._ready.
    // `sync` is the ClockFile that the early hook `mcu` built for this MCU (the main one, or a secondary one that points at the main one); the McuModel OWNS it.
    McuModel(Printer& printer, Config& config, std::shared_ptr<ClockFile> sync);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }               // mcu.py:1001 (the body is the mcu track's, contract 4.12)
    StatusVal get_status(double eventtime) override;         // mcu.py:1001-1002: {mcu_version, mcu_build_versions, mcu_constants}: version and build_versions of the dictionary, constants typed (Int or Str) in dictionary order
    void raw_send(McuMsg& msg);                              // serialhdl.SerialReader.send: the tape row serialqueue_send, then sink().send(msg); the ONLY caller of sink().send (4.5)
    ClockFile& clock();                                                  // the owned ClockFile
    // ---- config API (mcu.py:850-903, 960-965) ----
    // Section name without the "mcu " prefix: "mcu" for the main section (mcu.py:554-556). Recorders::Mcu::name and new_sink use it as it is; StartArgs::dictionary_json
    // is keyed "" for the main MCU and by name() for every other one ("rpi"), and run_config_phase (contract 4.14) applies the same mapping when it writes m and m2.
    const std::string& name() const;
    int create_oid();                                                    // _oid_count += 1; return _oid_count - 1
    void register_config_callback(std::function<void()> cb);
    void add_config_cmd(std::string cmd, bool is_init = false, bool on_restart = false);   // is_init wins over on_restart
    int64_t get_query_slot(int oid);                                     // print_time_to_clock(int(0. + 1.5)) + seconds_to_clock(oid * .01): oid * .01 FIRST, then * freq, then int()
    int64_t seconds_to_clock(double t);                                  // int(t * mcu_freq) through pynum::py_int; mcu_freq is 0 before identify
    int64_t print_time_to_clock(double print_time);
    double clock_to_print_time(int64_t clock);
    double estimated_print_time(double eventtime);                       // 0.0 (file mode)
    uint32_t alloc_command_queue();                                      // this MCU's sink queue ordinal
    CommandWrapper lookup_command(const std::string& msgformat, std::optional<uint32_t> cq = std::nullopt);
    std::optional<CommandWrapper> try_lookup_command(const std::string& msgformat);   // nullopt on ProtocolError
    QueryCommand lookup_query_command(const std::string& msgformat, const std::string& respformat, std::optional<int> oid = std::nullopt,
                                      std::optional<uint32_t> cq = std::nullopt, bool is_async = false);
    void request_move_queue_slot();                                      // _reserved_move_slots += 1
    void register_stepqueue(chelper::StepCompress* sc);                  // appended in McuStepper construction order
    void register_flush_callback(std::function<void(double flush_time, uint64_t flush_clock)> cb);   // called with (print_time, print_time_to_clock(print_time)), mcu.py:972: not the clear-history clock
    void flush_moves(double print_time, double clear_history_time);      // real (ToolHead._advance_flush_time calls it in the cut): steppersync_flush through chelper::StepperSync; McuError "Internal error in MCU '<name>' stepcompress" on a non-zero return
    bool is_fileoutput() const;                                          // true
    const Dictionary& dictionary() const;                                // empty until _mcu_identify
    double get_constant_float(const std::string& name);                  // ProtocolError "mcu '<n>': Firmware constant '<c>' not found" / "Unable to parse firmware constant <c>: <text>"
    int64_t get_constant_int(const std::string& name);
    std::optional<std::string> get_constant(const std::string& name);   // text; nullopt = absent (the `default=None` form)
    double get_max_stepper_error() const;                                // the value read as max_stepper_error (default 0.000025); stepper.py:101 needs it
    RecordingSink& sink();  chelper::SinkQueue& sink_queue();
    // PinChip (mcu.py:844-849): endstop -> McuEndstop, digital_out -> McuDigitalOut, pwm -> McuPwm, adc -> McuAdc; else PinError("pin type <t> not supported on mcu")
    std::shared_ptr<PinObject> setup_pin(const std::string& pin_type, KcPinParams& params) override;
private:
    friend class McuTrsync;                                  // reads the raw command queue of an ordinal (U.10)
    friend class TriggerDispatch;                            // start makes its completion through printer_.reactor().completion() (U.9, contract Changes 42)
    friend struct McuTestAccess;                             // test_mcu_disconnect.cpp reaches handle_disconnect: the plan 2 GCodeDispatch shell stops klippy:disconnect first (contract Changes 42)
    void handle_disconnect();                                // mcu.py:905-907: tape event DRAIN, then the row serialqueue_exit, then steppersync_.reset(); the klippy:disconnect handler (contract 4.12)
    // Private state of the whole mcu track, declared once here (U.3) so that no later task edits this header. Declaration order is destruction order
    // backwards: what this class owns and that references the SinkQueue (the reaper, the StepperSync, the trsync dispatchers) is declared after it and dies first.
    // The pin objects in pins_ are shared with the units that asked for them (heater, fan, output_pin, adc_temperature, the rails): they may outlive the McuModel, so
    // a destructor of a pin object must not touch this class's queues. Printer::~Printer destroys the registry from the back, which makes the later-built users die
    // before the McuModel, but a shared_ptr that something else still holds is not ordered by it.
    Printer& printer_;
    std::string name_;
    std::shared_ptr<ClockFile> sync_;                        // the owned clock (the main one, or a secondary that points at it)
    double max_stepper_error_ = 0.000025;                    // the value read as max_stepper_error
    RecordingSink* sink_ = nullptr;                          // owned by Printer's Recorders
    Dictionary dict_;                                        // empty until _mcu_identify (U.4)
    double mcu_freq_ = 0.0;                                  // MCU._mcu_freq: 0. until _mcu_identify (mcu.py:592)
    double stats_base_ = 0.0;                                // STATS_SUMSQ_BASE (U.4)
    std::optional<CommandWrapper> emergency_stop_, reset_, config_reset_;
    int oid_count_ = 0;
    std::vector<std::function<void()>> config_callbacks_;    // run over the live list by index (U.6)
    std::vector<std::string> config_cmds_, restart_cmds_, init_cmds_;
    int reserved_move_slots_ = 0;
    std::vector<chelper::StepCompress*> stepqueues_;         // not owned: McuStepper owns its StepCompress (U.10)
    std::vector<std::function<void(double, uint64_t)>> flush_callbacks_;
    std::vector<::command_queue*> raw_queues_;               // the shim queue of each ordinal, ordinal 0 = the default queue
    std::unique_ptr<chelper::SinkQueue> sink_queue_;
    struct QueueReaper { McuModel* m; ~QueueReaper(); };     // frees raw_queues_ through sink_queue_ once everything that uses them is gone
    QueueReaper queue_reaper_{this};
    std::unique_ptr<chelper::StepperSync> steppersync_;      // built by _connect (U.6)
    std::vector<std::shared_ptr<PinObject>> pins_;           // objects built through setup_pin, kept alive here (U.11)
    bool status_ready_ = false;                              // MCU._get_status_info is filled: set as the last statement of _mcu_identify (mcu.py:821-823, U.2)
    bool sq_live_ = false;                                   // SerialReader.serialqueue is not None: set where _connect_file allocates it, cleared by disconnect (serialhdl.py:208-216, U.4)
};

class McuTrsync {           // mcu.MCU_trsync (mcu.py:105-171); not in the registry
public:
    static constexpr int kReasonEndstopHit = 1, kReasonHostRequest = 2, kReasonPastEndTime = 3, kReasonCommsTimeout = 4;   // mcu.py:106-109
    McuTrsync(McuModel& mcu, chelper::TrDispatch& dispatch);   // create_oid, alloc_command_queue, register_config_callback, klippy:shutdown handler "MCU_trsync._shutdown" (shell, plan 4); the callback does config_trsync, the restart trsync_start, five lookups on its own queue (the fourth a query lookup), three unqueued tag lookups and trdispatch_mcu_alloc (F1 5.3)
    McuTrsync(const McuTrsync&) = delete;                     // the registered callbacks capture `this`
    McuTrsync(McuTrsync&&) = delete;
    McuTrsync& operator=(const McuTrsync&) = delete;
    McuTrsync& operator=(McuTrsync&&) = delete;
    McuModel& get_mcu();
    int get_oid() const;
    uint32_t get_command_queue() const;
    void add_stepper(McuStepper& stepper);                     // skips a stepper already in the list (mcu.py:132-135)
    std::vector<McuStepper*> get_steppers() const;
    // contract 4.12: bodies (plan 3 U.8); the live branch of stop (is_fileoutput() false) is NotPortedError("MCU_trsync.stop live branch", 5)
    void start(double print_time, double report_offset, std::shared_ptr<Completion> trigger_completion, double expire_timeout);   // :191-212
    void set_home_end_time(double home_end_time);            // :213-214
    int stop();                                              // :215-224: in file mode returns kReasonEndstopHit before any query
private:
    void build_config();                                       // the registered config callback (mcu.py:156-189)
    McuModel& mcu_;
    chelper::TrDispatch& dispatch_;                            // owned by the TriggerDispatch that owns this object
    std::vector<McuStepper*> steppers_;                        // not owned
    int oid_;
    uint32_t cmd_queue_;                                       // this trsync's own command queue ordinal
    std::optional<CommandWrapper> start_cmd_, set_timeout_cmd_, trigger_cmd_, stepper_stop_cmd_;
    std::optional<QueryCommand> query_cmd_;
    chelper::TrDispatch::Mcu dispatch_mcu_{nullptr};           // owned by `dispatch_`; set by build_config
    std::shared_ptr<Completion> trigger_completion_;           // MCU_trsync._trigger_completion: set by start, reset by stop
    std::optional<int64_t> home_end_clock_;                    // MCU_trsync._home_end_clock: None until set_home_end_time, reset by start
};
class TriggerDispatch {      // mcu.py:226-285
public:
    explicit TriggerDispatch(McuModel& mcu);      // trdispatch_alloc (chelper::TrDispatch), then McuTrsync(mcu, *this): oid, command queue, callback, klippy:shutdown handler "MCU_trsync._shutdown"
    TriggerDispatch(const TriggerDispatch&) = delete;                // its McuTrsync callbacks capture the McuTrsync address and reference trdispatch_
    TriggerDispatch(TriggerDispatch&&) = delete;
    TriggerDispatch& operator=(const TriggerDispatch&) = delete;
    TriggerDispatch& operator=(TriggerDispatch&&) = delete;
    int get_oid() const; uint32_t get_command_queue() const;
    // the per-MCU trsync lookup (mcu.py:240-255): the McuTrsync whose MCU is the stepper's, else a NEW McuTrsync for that MCU (own oid, command queue, config callback
    // and klippy:shutdown handler, appended to the list), then McuTrsync::add_stepper; ConfigError("Multi-mcu homing not supported on multi-mcu shared axis") when a
    // `stepper_*` name has a same-axis stepper (the first 9 characters of the name) in another trsync's list
    void add_stepper(McuStepper& stepper);
    std::vector<McuStepper*> get_steppers() const;
    // contract 4.12: bodies (plan 3 U.9); the live branch of wait_end (is_fileoutput() false) is NotPortedError("TriggerDispatch.wait_end live branch", 5)
    std::shared_ptr<Completion> start(double print_time);    // :258-271
    void wait_end(double home_end_time);                     // :272-277: set_home_end_time, completes the trigger with true in file mode, waits
    int stop();                                              // :278-285: trdispatch_stop, every McuTrsync::stop; the first result >= kReasonCommsTimeout, else the first
private:
    chelper::TrDispatch trdispatch_;                    // declared BEFORE the trsyncs: they reference it and die first
    std::vector<std::unique_ptr<McuTrsync>> trsyncs_;
    std::shared_ptr<Completion> trigger_completion_;   // TriggerDispatch._trigger_completion: made by start, completed by wait_end in file mode
};
class McuEndstop : public EndstopObject {        // mcu.MCU_endstop (mcu.py:287-353); the endstop protocol of endstop.h (contract 4.12)
public:
    McuEndstop(McuModel& mcu, KcPinParams& params);   // create_oid FIRST, register_config_callback, THEN TriggerDispatch (oid N endstop, N + 1 trsync)
    McuEndstop(const McuEndstop&) = delete;                    // the registered callback captures `this`
    McuEndstop(McuEndstop&&) = delete;
    McuEndstop& operator=(const McuEndstop&) = delete;
    McuEndstop& operator=(McuEndstop&&) = delete;
    McuModel& get_mcu() override; void add_stepper(McuStepper& stepper) override; std::vector<McuStepper*> get_steppers() const override;
    // _build_config (callback): config_endstop oid=%d pin=%s pull_up=%d; add_config_cmd("endstop_home oid=%d clock=%d ... trsync_oid=0 trigger_reason=0", on_restart=True); two lookups on the trsync queue
    // contract 4.12: bodies (plan 3 U.10); the live branches of home_wait and query_endstop (is_fileoutput() false) are NotPortedError("MCU_endstop.<fn> live branch", 5)
    std::shared_ptr<Completion> home_start(double print_time, double sample_time, int sample_count, double rest_time, bool triggered = true) override;   // mcu.py:322-333
    double home_wait(double home_end_time) override;         // :334-347
    int query_endstop(double print_time) override;           // :348-353
private:
    void build_config();                                     // the registered config callback (mcu.py:306-322)
    McuModel& mcu_;
    std::string pin_;                                        // pin_params['pin']
    int pullup_;                                             // pin_params['pullup'] (0, 1 or -1)
    int invert_;                                             // pin_params['invert'] (0 or 1)
    int oid_;                                                // the endstop's own oid, taken FIRST (mcu.py:292)
    int64_t rest_ticks_ = 0;                                 // MCU_endstop._rest_ticks: set by home_start, read by the live branch of home_wait
    std::unique_ptr<TriggerDispatch> dispatch_;              // built after the callback is registered: its trsync takes oid + 1
    std::optional<CommandWrapper> home_cmd_;                 // endstop_home on the trsync's command queue
    std::optional<QueryCommand> query_cmd_;                  // endstop_query_state / endstop_state on the same queue
};
class McuDigitalOut : public PinObject {         // mcu.MCU_digital_out (mcu.py:355-396)
public:
    McuDigitalOut(McuModel& mcu, KcPinParams& params);   // registers its callback; start = shutdown = invert; max_duration 2.
    McuDigitalOut(const McuDigitalOut&) = delete;              // the registered callback captures `this`
    McuDigitalOut(McuDigitalOut&&) = delete;
    McuDigitalOut& operator=(const McuDigitalOut&) = delete;
    McuDigitalOut& operator=(McuDigitalOut&&) = delete;
    McuModel& get_mcu(); void setup_max_duration(double max_duration);
    void setup_start_value(double start_value, double shutdown_value);   // mcu.py:370
    // _build_config: texts and order of F1 5.3: pins.error "Pin with max duration must have start value equal to shutdown value" / "Digital pin max duration too large", request_move_queue_slot, create_oid, config_digital_out, update_digital_out (on_restart), alloc_command_queue, lookup_command("queue_digital_out oid=%c clock=%u on_ticks=%u")
    void set_digital(double print_time, int value);              // mcu.py:392-396 (contract 4.12): queue_digital_out at print_time_to_clock(print_time), minclock = last_clock_, reqclock = clock
private:
    void build_config();                                     // the registered config callback (mcu.py:372-388)
    McuModel& mcu_;
    std::string pin_;                                        // pin_params['pin']
    int invert_;                                             // pin_params['invert'] (0 or 1)
    int start_value_;                                        // (not not start_value) ^ invert; both default to invert
    int shutdown_value_;
    double max_duration_ = 2.;
    int oid_ = -1;                                           // None until _build_config
    std::optional<CommandWrapper> set_cmd_;                  // queue_digital_out on this pin's own command queue
    int64_t last_clock_ = 0;                                 // _last_clock: the clock of the previous set_digital (mcu.py:364)
};
class McuPwm : public PinObject {                // mcu.MCU_pwm (mcu.py:398-483)
public:
    McuPwm(McuModel& mcu, KcPinParams& params);
    McuPwm(const McuPwm&) = delete;                            // the registered callback captures `this`
    McuPwm(McuPwm&&) = delete;
    McuPwm& operator=(const McuPwm&) = delete;
    McuPwm& operator=(McuPwm&&) = delete;
    McuModel& get_mcu(); void setup_max_duration(double max_duration);
    void setup_cycle_time(double cycle_time, bool hardware_pwm = false);
    void setup_start_value(double start_value, double shutdown_value);   // mcu.py:419
    // _build_config: alloc_command_queue FIRST, _last_clock = print_time_to_clock(0. + .200), software branch (config_digital_out, set_digital_out_pwm_cycle, init queue_digital_out) or hardware branch (config_pwm_out with the %d of floats, PWM_MAX): F1 5.3
    [[noreturn]] void set_pwm(double print_time, double value);   // mcu.py:476; NotPortedError plan 4
private:
    void build_config();                                     // the registered config callback (mcu.py:431-473)
    McuModel& mcu_;
    bool hardware_pwm_ = false;
    double cycle_time_ = 0.100;
    double max_duration_ = 2.;
    int oid_ = -1;                                           // None until _build_config
    std::string pin_;                                        // pin_params['pin']
    int invert_;                                             // pin_params['invert'] (0 or 1)
    double start_value_;                                     // real(invert); setup_start_value inverts and clamps to [0, 1]
    double shutdown_value_;
    int64_t last_clock_ = 0;
    double pwm_max_ = 0.;
    std::optional<CommandWrapper> set_cmd_;                  // queue_pwm_out or queue_digital_out on this pin's own command queue
};
class McuAdc : public PinObject {                // mcu.MCU_adc (mcu.py:485-541)
public:
    McuAdc(McuModel& mcu, KcPinParams& params);
    McuAdc(const McuAdc&) = delete;                            // the registered callback captures `this`
    McuAdc(McuAdc&&) = delete;
    McuAdc& operator=(const McuAdc&) = delete;
    McuAdc& operator=(McuAdc&&) = delete;
    McuModel& get_mcu();
    void setup_adc_sample(double sample_time, int sample_count, double minval = 0., double maxval = 1., int range_check_count = 0);   // mcu.py:499: sample_count is required
    void setup_adc_callback(double report_time, std::function<void(double read_time, double read_value)> callback);
    // _build_config: no oid when sample_count is 0; create_oid, config_analog_in oid=%d pin=%s, clock = get_query_slot(oid), ADC_MAX through get_constant_float, min and max samples through pynum::py_int (the math.ceil site through py_int of std::ceil), the init query_analog_in line
    [[noreturn]] void handle_analog_in_state(const std::vector<Value>& response);   // NotPortedError("MCU_adc._handle_analog_in_state: plan 4")
private:
    void build_config();                                     // the registered config callback (mcu.py:513-541)
    McuModel& mcu_;
    std::string pin_;                                        // pin_params['pin']
    double min_sample_ = 0.;                                 // the minval and maxval fractions of setup_adc_sample until _build_config scales them
    double max_sample_ = 0.;
    double sample_time_ = 0.;
    double report_time_ = 0.;
    int sample_count_ = 0;                                   // 0 until setup_adc_sample: then _build_config makes no oid
    int range_check_count_ = 0;
    int oid_ = -1;                                           // None until _build_config
    std::function<void(double, double)> callback_;           // only called by _handle_analog_in_state, a shell in file mode
};
}
