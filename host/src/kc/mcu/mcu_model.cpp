// SPDX-License-Identifier: GPL-3.0-only
// McuModel (contract 4.12): MCU.__init__ (mcu.py:550-616), the handler registrations and the parts of the config API that need no dictionary. The
// body of each handler that a later task fills is a lambda in the constructor, so that the private state it reaches needs no header change.
#include <ph/cfg/modules.h>
#include <ph/kc/errors.h>
#include <ph/kc/labels_mcu.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/printer.h>
#include <ph/kc/pyval.h>
#include <string>
#include <utility>

namespace ph::kc {

namespace {

// MCU.__init__ (mcu.py:554-556): the section name without its "mcu " prefix
std::string name_of(const std::string& section_name) {
    static const std::string prefix = "mcu ";
    return section_name.compare(0, prefix.size(), prefix) == 0 ? section_name.substr(prefix.size()) : section_name;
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
    printer_.register_event_handler("klippy:mcu_identify", lbl::MCUMcuIdentify, [](const EventArgs&) {});   // U.4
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
