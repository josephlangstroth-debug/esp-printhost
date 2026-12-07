// SPDX-License-Identifier: GPL-3.0-only
// McuModel (contract 4.12): MCU.__init__ (mcu.py:550-616), the handler registrations, _mcu_identify (mcu.py:656-675, 799-826), the firmware
// constants and the clock arithmetic of the config API. The body of each handler that a later task fills is a lambda in the constructor, so
// that the private state it reaches needs no header change.
#include <ph/cfg/modules.h>
#include <ph/gcode_rt/py_num.h>
#include <ph/kc/errors.h>
#include <ph/kc/labels_mcu.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/printer.h>
#include <ph/kc/pynum.h>
#include <ph/kc/pyval.h>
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
        sync_->connect_file(*sink_, get_constant_float("CLOCK_FREQ"), printer_.reactor().monotonic());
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
    });
    printer_.register_event_handler("klippy:connect", lbl::MCUConnect, [](const EventArgs&) {});            // U.6
    printer_.register_event_handler("klippy:shutdown", lbl::MCUShutdown, [](const EventArgs&) {
        throw NotPortedError(lbl::MCUShutdown, 4);
    });
    printer_.register_event_handler("klippy:disconnect", lbl::MCUDisconnect, [](const EventArgs&) {
        throw NotPortedError(lbl::MCUDisconnect, 4);
    });
    printer_.register_event_handler("klippy:ready", lbl::MCUReady, [](const EventArgs&) {});   // a file-mode _ready returns at once
}

const std::string& McuModel::name() const { return name_; }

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

// The dispatch skeleton: U.11 replaces the body by the four-way dispatch (mcu.py:844-849). It also gives McuModel its vtable at link time.
std::shared_ptr<PinObject> McuModel::setup_pin(const std::string& pin_type, KcPinParams&) {
    throw PinError("pin type " + pin_type + " not supported on mcu");
}

}  // namespace ph::kc
