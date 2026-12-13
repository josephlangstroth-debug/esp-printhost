// SPDX-License-Identifier: GPL-3.0-only
// McuModel (contract 4.12): MCU.__init__ (mcu.py:550-616), the handler registrations, _mcu_identify (mcu.py:656-675, 799-826), the firmware
// constants and the clock arithmetic of the config API. The body of each handler that a later task fills is a lambda in the constructor, so
// that the private state it reaches needs no header change.
#include "ph/cfg/crc32.h"
#include "ph/cfg/modules.h"
#include "ph/gcode_rt/py_num.h"
#include <ph/kc/cmdenc.h>
#include <ph/kc/errors.h>
#include <ph/kc/labels_mcu.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/printer.h>
#include <ph/kc/pynum.h>
#include <ph/kc/pyval.h>
#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

namespace {

// MCU.__init__ (mcu.py:554-556): the section name without its "mcu " prefix
std::string name_of(const std::string& section_name) {
    static const std::string prefix = "mcu ";
    return section_name.compare(0, prefix.size(), prefix) == 0 ? section_name.substr(prefix.size()) : section_name;
}

// str.split(','): every piece is kept, empty ones too, and an empty text gives one empty piece
std::vector<std::string> split_commas(const std::string& text) {
    std::vector<std::string> out;
    size_t from = 0;
    for (;;) {
        size_t at = text.find(',', from);
        if (at == std::string::npos) break;
        out.push_back(text.substr(from, at - from));
        from = at + 1;
    }
    out.push_back(text.substr(from));
    return out;
}

// "Unknown value '<v>' in enumeration '<e>'" (msgproto's enumeration_error text) into its two fields; false for any other text
bool split_enum_error(const std::string& text, std::string& enum_name, std::string& enum_value) {
    static const std::string head = "Unknown value '";
    static const std::string mid = "' in enumeration '";
    if (text.compare(0, head.size(), head) != 0 || text.back() != '\'') return false;
    size_t at = text.rfind(mid);
    if (at == std::string::npos || at < head.size()) return false;
    enum_value = text.substr(head.size(), at - head.size());
    enum_name = text.substr(at + mid.size(), text.size() - 1 - (at + mid.size()));
    return true;
}

}  // namespace

McuModel::QueueReaper::~QueueReaper() {
    if (!m->sink_queue_) return;
    for (::command_queue* cq : m->raw_queues_) m->sink_queue_->free_command_queue(cq);
    m->raw_queues_.clear();
}

McuModel::McuModel(Printer& printer, Config& config, std::shared_ptr<ClockFile> sync)
    : printer_(printer), name_(name_of(config.get_name())), sync_(std::move(sync)) {
    // The tracked reads of Klipper's order (serial or canbus_uuid, baud, restart_method, max_stepper_error) and the chip registration (ph_cfg texts)
    ph::cfg::PinSpace& space = printer_.pins().space();
    translate_errors([&] { ph::cfg::load_mcu(config.raw(), space); });
    printer_.pins().attach_chip(name_, this);
    // Re-reads with note_valid = false: no tracker effect, the value of max_stepper_error is kept (mcu.py:560-576, 593-594)
    if (is_none(config.get("canbus_uuid", PyVal::none(), false))) config.get("serial", std::nullopt, false);
    max_stepper_error_ = as_real(config.getfloat("max_stepper_error", PyVal::real(0.000025), PyNum::real(0.0), {}, {}, {}, false));
    // One sink per MCU and its queue; the default command queue is allocated FIRST (serialhdl.py:24)
    sink_ = &printer_.recorders().new_sink(name_);
    sink_queue_ = std::make_unique<chelper::SinkQueue>(*sink_);
    alloc_command_queue();
    printer_.load_object(config, "error_mcu", Printer::OnMissing::Raise, lbl::MCUInit);
    printer_.register_event_handler("klippy:firmware_restart", lbl::MCUFirmwareRestart, [](const EventArgs&) {
        throw NotPortedError(lbl::MCUFirmwareRestart, 5);
    });
    printer_.register_event_handler("klippy:mcu_identify", lbl::MCUMcuIdentify, [this](const EventArgs&) {
        // _connect_file (mcu.py:665-681): the dictionary file of this MCU, keyed "" for the main one. A missing file is open(None), a TypeError
        const auto& files = printer_.start_args().dictionary_json;
        auto file = files.find(name_ == "mcu" ? std::string() : name_);
        if (file == files.end()) throw KcError("expected str, bytes or os.PathLike object, not NoneType");
        std::string err;
        emergency_stop_.reset(); reset_.reset(); config_reset_.reset();   // they point into the dictionary that load_json is about to replace
        if (!dict_.load_json(file->second, &err)) throw ProtocolError("mcu '" + name_ + "': Error during identify: " + err);
        // The tape rows of serialhdl.connect_file and ClockSync.connect_file (contract 4.5, D23; TAPE/m01 rows 39-40): the descriptor is 11 + 3 * k for the
        // k-th sink of the recorders (the identify handlers run in construction order), the clock estimate the values the sink took
        chan::TapeLog& tape = printer_.recorders().tape;
        using Arg = chan::TapeLog::Arg;
        if (tape.enabled()) {
            const auto& mcus = printer_.recorders().mcus;
            size_t k = 0;
            while (k < mcus.size() && mcus[k].sink.get() != sink_) k++;
            tape.call_new("serialqueue_alloc", {Arg::i(11 + 3 * static_cast<int64_t>(k)), Arg::ch('f'), Arg::i(0)}, "serialqueue", sink_queue_->raw());
        }
        sq_live_ = true;   // SerialReader.connect_file: serialqueue_alloc after process_identify (serialhdl.py:201-204)
        const double freq = get_constant_float("CLOCK_FREQ");
        sync_->connect_file(*sink_, freq, printer_.reactor().monotonic());
        if (tape.enabled()) {
            const RecordingSink::ClockEst* e = sink_->clock_est();
            tape.call("serialqueue_set_clock_est", {Arg::h("serialqueue", sink_queue_->raw()), Arg::d(e->est_freq), Arg::d(e->conv_time), Arg::u(e->conv_clock),
                                                    Arg::u(e->last_clock)});
        }
        // mcu.py:799-826: the reserved pins in the dictionary's key order, the clock and sums base, the lookups
        ph::cfg::PinResolver& resolver = printer_.pins().get_pin_resolver(name_);
        static const std::string reserve_prefix = "RESERVE_PINS_";
        for (const auto& constant : dict_.constants()) {
            if (constant.first.compare(0, reserve_prefix.size(), reserve_prefix) != 0) continue;
            for (const std::string& pin : split_commas(constant.second))
                translate_errors([&] { resolver.reserve_pin(pin, constant.first.substr(reserve_prefix.size())); });
        }
        mcu_freq_ = get_constant_float("CLOCK_FREQ");
        stats_base_ = get_constant_float("STATS_SUMSQ_BASE");
        // mcu.py _mcu_identify: emergency_stop must exist, reset and config_reset may not (the linux dictionary has no reset)
        emergency_stop_ = lookup_command("emergency_stop");
        reset_ = try_lookup_command("reset");
        config_reset_ = try_lookup_command("config_reset");
        // msgparser.get_constant('CANBUS_BRIDGE', 0) is the text of the constant: any non-empty text is true, even "0"
        std::optional<std::string> bridge = get_constant("CANBUS_BRIDGE");
        if (bridge && !bridge->empty()) {
            printer_.register_event_handler("klippy:firmware_restart", lbl::MCUFirmwareRestartBridge, [](const EventArgs&) {
                throw NotPortedError(lbl::MCUFirmwareRestartBridge, 5);
            });
        }
        // mcu.py:821-823: _get_status_info is filled only here, so an identify that fails earlier leaves get_status empty
        status_ready_ = true;
    });
    printer_.register_event_handler("klippy:connect", lbl::MCUConnect, [this](const EventArgs&) {
        // MCU._connect in file mode. _send_get_config (mcu.py:717-722) looks up both formats of the query and, in file mode, answers
        // {is_config 0, move_count 500, crc 0} without sending (a lookup that fails is the first thing that can throw)
        static const int kFileModeMoveCount = 500;
        auto send_get_config = [this] {
            lookup_query_command("get_config", "config is_config=%c crc=%u is_shutdown=%c move_count=%hu");
            return kFileModeMoveCount;
        };
        // one line of config or init: SerialReader.send is create_command then raw_send(cmd, 0, 0, default queue) (serialhdl.py:256-258)
        auto send_line = [this](const std::string& line) {
            McuMsg msg;
            std::string err;
            if (!CommandEncoder(dict_).create_command(line, msg.bytes, &err)) {
                std::string enum_name, enum_value;
                if (split_enum_error(err, enum_name, enum_value)) {   // msgproto.enumeration_error
                    if (enum_name == "pin") throw ConfigError("Pin '" + enum_value + "' is not a valid pin name on mcu '" + name_ + "'");
                    throw EnumerationError(err, enum_name, enum_value);
                }
                throw ProtocolError("mcu '" + name_ + "': " + err);
            }
            raw_send(msg);   // cq 0, min_clock = req_clock = notify_id = 0, from_python
        };
        // MCU._send_config(None)
        auto send_config = [this, &send_line] {
            // `for cb in self._config_callbacks` runs over the live list (mcu.py:678-679): by index, the size re-read each pass, and the function
            // copied first (a callback that registers another one may reallocate the list under the running function)
            for (size_t i = 0; i < config_callbacks_.size(); i++) {
                std::function<void()> cb = config_callbacks_[i];
                cb();
            }
            config_cmds_.insert(config_cmds_.begin(), "allocate_oids count=" + std::to_string(oid_count_));
            // pin names are resolved in the config, restart and init lists, in that order (a reserved or aliased pin throws the library's PinError)
            translate_errors([this] {
                ph::cfg::PinResolver& resolver = printer_.pins().get_pin_resolver(name_);
                for (std::vector<std::string>* list : {&config_cmds_, &restart_cmds_, &init_cmds_})
                    for (std::string& cmd : *list) cmd = resolver.update_command(cmd);
            });
            std::string joined;
            for (size_t i = 0; i < config_cmds_.size(); i++) {
                if (i != 0) joined += "\n";
                joined += config_cmds_[i];
            }
            const uint32_t crc = ph::cfg::crc32_update(0, joined.data(), joined.size());
            add_config_cmd("finalize_config crc=" + std::to_string(crc));   // appended after the rewrite: not resolved, not in the checksum
            for (const std::string& line : config_cmds_) send_line(line);
            for (const std::string& line : init_cmds_) send_line(line);
        };
        send_get_config();                    // is_config is 0: not configured yet
        send_config();
        const int move_count = send_get_config();
        if (move_count < reserved_move_slots_) throw McuError("Too few moves available on MCU '" + name_ + "'");
        steppersync_ = std::make_unique<chelper::StepperSync>(sink_queue_->raw(), stepqueues_, move_count - reserved_move_slots_);
        steppersync_->set_time(0.0, mcu_freq_);
    });
    printer_.register_event_handler("klippy:shutdown", lbl::MCUShutdown, [](const EventArgs&) {
        throw NotPortedError(lbl::MCUShutdown, 4);
    });
    printer_.register_event_handler("klippy:disconnect", lbl::MCUDisconnect, [this](const EventArgs&) { handle_disconnect(); });
    printer_.register_event_handler("klippy:ready", lbl::MCUReady, [](const EventArgs&) {});   // a file-mode _ready returns at once
}

const std::string& McuModel::name() const { return name_; }

// ---- config API (mcu.py:850-860, 960-965) ----

int McuModel::create_oid() { return oid_count_++; }

void McuModel::register_config_callback(std::function<void()> cb) { config_callbacks_.push_back(std::move(cb)); }

// is_init wins over on_restart
void McuModel::add_config_cmd(std::string cmd, bool is_init, bool on_restart) {
    if (is_init) init_cmds_.push_back(std::move(cmd));
    else if (on_restart) restart_cmds_.push_back(std::move(cmd));
    else config_cmds_.push_back(std::move(cmd));
}

void McuModel::request_move_queue_slot() { reserved_move_slots_++; }

// ---- move queue tracking (mcu.py:960-980) ----

// the queues belong to the caller and must outlive the steppersync that _connect builds from this list
void McuModel::register_stepqueue(chelper::StepCompress* sc) { stepqueues_.push_back(sc); }

void McuModel::register_flush_callback(std::function<void(double, uint64_t)> cb) { flush_callbacks_.push_back(std::move(cb)); }

void McuModel::flush_moves(double print_time, double clear_history_time) {
    if (!steppersync_) return;
    const int64_t clock = print_time_to_clock(print_time);
    if (clock < 0) return;
    // `for cb in self._flush_callbacks` runs over the live list: by index, the size re-read each pass, the function copied first
    for (size_t i = 0; i < flush_callbacks_.size(); i++) {
        std::function<void(double, uint64_t)> cb = flush_callbacks_[i];
        cb(print_time, static_cast<uint64_t>(clock));
    }
    const int64_t clear_history_clock = std::max<int64_t>(0, print_time_to_clock(clear_history_time));
    if (steppersync_->flush(static_cast<uint64_t>(clock), static_cast<uint64_t>(clear_history_clock)) != 0)
        throw McuError("Internal error in MCU '" + name_ + "' stepcompress");
}

const Dictionary& McuModel::dictionary() const { return dict_; }

// msgparser.get_constant(name, None): the text of the constant (str of the JSON value), nullopt when absent
std::optional<std::string> McuModel::get_constant(const std::string& name) {
    std::string text;
    if (!dict_.config_str(name, text)) return std::nullopt;
    return text;
}

// msgproto.get_constant (msgproto.py:426-436) behind the error prefix of the MCU: the text is parsed as a whole, as Python parses a real and an integer
double McuModel::get_constant_float(const std::string& name) {
    std::optional<std::string> text = get_constant(name);
    if (!text) throw ProtocolError("mcu '" + name_ + "': Firmware constant '" + name + "' not found");
    double value = 0.0;
    if (!ph::gc::py_float(*text, value)) throw ProtocolError("mcu '" + name_ + "': Unable to parse firmware constant " + name + ": " + *text);
    return value;
}

int64_t McuModel::get_constant_int(const std::string& name) {
    std::optional<std::string> text = get_constant(name);
    if (!text) throw ProtocolError("mcu '" + name_ + "': Firmware constant '" + name + "' not found");
    int64_t value = 0;
    if (!ph::gc::py_int(*text, value)) throw ProtocolError("mcu '" + name_ + "': Unable to parse firmware constant " + name + ": " + *text);
    return value;
}

// ---- clock arithmetic (mcu.py:862-867, 896-901) ----

// int(time * self._mcu_freq): _mcu_freq is 0. until _mcu_identify (mcu.py:592)
int64_t McuModel::seconds_to_clock(double t) { return pynum::py_int(t * mcu_freq_); }

int64_t McuModel::print_time_to_clock(double print_time) { return sync_->print_time_to_clock(print_time); }

double McuModel::clock_to_print_time(int64_t clock) { return sync_->clock_to_print_time(clock); }

// file mode: the dummy of _connect_file (mcu.py:673-675)
double McuModel::estimated_print_time(double eventtime) { return sync_->estimated_print_time(eventtime); }

// mcu.py:862-865: the slot first (oid * .01, then the frequency, then int()), then the clock of int(estimated print time + 1.5)
int64_t McuModel::get_query_slot(int oid) {
    int64_t slot = seconds_to_clock(oid * .01);
    int64_t t = pynum::py_int(estimated_print_time(printer_.reactor().monotonic()) + 1.5);
    return print_time_to_clock(static_cast<double>(t)) + slot;
}

ClockFile& McuModel::clock() { return *sync_; }

uint32_t McuModel::alloc_command_queue() {
    raw_queues_.push_back(sink_queue_->alloc_command_queue());
    return static_cast<uint32_t>(raw_queues_.size() - 1);
}

bool McuModel::is_fileoutput() const { return sink_->is_fileoutput(); }

double McuModel::get_max_stepper_error() const { return max_stepper_error_; }

RecordingSink& McuModel::sink() { return *sink_; }

chelper::SinkQueue& McuModel::sink_queue() { return *sink_queue_; }

// mcu.py:844-849 (_pin_classes): the four pin types of an MCU; each object registers its config callback in its constructor and is kept alive here
std::shared_ptr<PinObject> McuModel::setup_pin(const std::string& pin_type, KcPinParams& params) {
    std::shared_ptr<PinObject> obj;
    if (pin_type == "endstop") obj = std::make_shared<McuEndstop>(*this, params);
    else if (pin_type == "digital_out") obj = std::make_shared<McuDigitalOut>(*this, params);
    else if (pin_type == "pwm") obj = std::make_shared<McuPwm>(*this, params);
    else if (pin_type == "adc") obj = std::make_shared<McuAdc>(*this, params);
    else throw PinError("pin type " + pin_type + " not supported on mcu");
    pins_.push_back(obj);
    return obj;
}

// ---- plan 3 (contract 4.12; mcu): NotPortedError stubs of T0.7 ----

// mcu.py:1001-1002: dict(_get_status_info), empty until _mcu_identify fills it (mcu.py:602, 821-823): the version, the build versions and the
// constants of the dictionary, each constant an Int or a Str in dictionary order (msgproto.get_constants)
StatusVal McuModel::get_status(double) {
    StatusVal out = StatusVal::dict();
    if (!status_ready_) return out;
    out.set("mcu_version", StatusVal::str(dict_.version()));
    out.set("mcu_build_versions", StatusVal::str(dict_.build_versions()));
    StatusVal constants = StatusVal::dict();
    for (const DictConstant& c : dict_.typed_constants())
        constants.set(c.name, c.is_int ? StatusVal::integer(c.int_value) : StatusVal::str(c.str_value));
    out.set("mcu_constants", std::move(constants));
    return out;
}

// serialhdl.SerialReader.send (serialhdl.py:256-258): the tape row serialqueue_send with the clocks the call was given (before the clamp) and notify_id,
// then the sink. The only two callers are CommandWrapper::send and the config and init lines of the connect handler (contract 4.5).
void McuModel::raw_send(McuMsg& msg) {
    chan::TapeLog& tape = printer_.recorders().tape;
    if (tape.enabled()) {
        using Arg = chan::TapeLog::Arg;
        tape.call("serialqueue_send", {Arg::h("serialqueue", sink_queue_->raw()), Arg::h("command_queue", raw_queues_.at(msg.cq)),
                                       Arg::bytes(msg.bytes.data(), msg.bytes.size()), Arg::i(static_cast<int64_t>(msg.bytes.size())), Arg::u(msg.min_clock),
                                       Arg::u(msg.req_clock), Arg::u(msg.notify_id)});
    }
    sink_->send(msg);
}

// mcu.py:905-907 (private; the klippy:disconnect handler): _serial.disconnect() acts only while the serialqueue exists (serialhdl.py:208-216) and leaves it
// None, then _steppersync = None, so flush_moves returns at once (mcu.py:966-967). While the serialqueue exists the tape gets the event DRAIN and then the
// row serialqueue_exit (hooks.py install_drain; TAPE/m01 rows 180-181), before the reset, as SerialReader.disconnect runs before _steppersync = None.
void McuModel::handle_disconnect() {
    chan::TapeLog& tape = printer_.recorders().tape;
    if (sq_live_ && tape.enabled()) {
        using Arg = chan::TapeLog::Arg;
        tape.event("DRAIN");
        tape.call("serialqueue_exit", {Arg::h("serialqueue", sink_queue_->raw())});
    }
    sq_live_ = false;
    steppersync_.reset();
}

}  // namespace ph::kc
