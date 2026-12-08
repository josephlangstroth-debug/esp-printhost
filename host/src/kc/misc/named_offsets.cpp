// SPDX-License-Identifier: GPL-3.0-only
// [named_offsets] (R/named_offsets.py:79-140, 347-353; F2c 3.3): the constructor reads no option, registers the connect and motor-off handlers and the three
// offset commands; _handle_connect takes over SAVE_GCODE_STATE, RESTORE_GCODE_STATE and GET_POSITION, looks up ratos and puts the object into the
// gcode_move transform chain. get_position of the transform is real (GCodeMove._handle_ready walks the whole chain through reset_last_position); move and
// every command body are shells.
#include "shell.h"
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/gcode_move.h>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {
namespace {

class NamedOffsetManager : public Module, public MoveTransform {
public:
    NamedOffsetManager(Printer& printer, Config& config) : printer_(printer), name_(config.get_name()) {
        printer.register_event_handler("klippy:connect", lbl::NamedOffsetManagerHandleConnect, [this](const EventArgs&) { handle_connect(); });
        printer.register_event_handler("stepper_enable:motor_off", lbl::NamedOffsetManagerHandleMotorOff,
                                       shell_event(lbl::NamedOffsetManagerHandleMotorOff, 3));
        GCodeDispatch& gcode = printer.gcode();
        gcode.register_command("GET_NAMED_OFFSETS", lbl::NamedOffsetManagerCmdGETNAMEDOFFSETS, shell_handler(lbl::NamedOffsetManagerCmdGETNAMEDOFFSETS, 4), false,
                               "Report information about named offsets");
        gcode.register_command("SET_NAMED_OFFSET", lbl::NamedOffsetManagerCmdSETNAMEDOFFSET, shell_handler(lbl::NamedOffsetManagerCmdSETNAMEDOFFSET, 4), false,
                               "Set a named offset.");
        gcode.register_command("RESET_NAMED_OFFSET", lbl::NamedOffsetManagerCmdRESETNAMEDOFFSET, shell_handler(lbl::NamedOffsetManagerCmdRESETNAMEDOFFSET, 4),
                               false,
                               "Reset a named offset, or one or more offsets by signalling an event. This is equivalent to setting all components of the offset to zero.");
    }
    const char* class_label() const override { return "NamedOffsetManager"; }
    bool has_get_status() const override { return true; }

    // gcode_move transform compliance (R/named_offsets.py:347-353): the next transform's position without the combined offset
    std::vector<double> get_position() override {
        if (!next_transform_) throw KcError("NamedOffsetManager.get_position: no next transform");
        std::vector<double> pos = next_transform_->get_position();
        for (size_t i = 0; i < 4 && i < pos.size(); i++) pos[i] -= combined_offset_[i];
        return pos;
    }
    void move(const std::vector<double>&, double) override { throw NotPortedError("NamedOffsetManager.move", 3); }

private:
    // R/named_offsets.py:115-123
    void handle_connect() {
        original_save_gcode_state_ = override_command("SAVE_GCODE_STATE", lbl::NamedOffsetManagerCmdSAVEGCODESTATE, false);
        original_restore_gcode_state_ = override_command("RESTORE_GCODE_STATE", lbl::NamedOffsetManagerCmdRESTOREGCODESTATE, false);
        original_get_position_ = override_command("GET_POSITION", lbl::NamedOffsetManagerCmdGETPOSITION, true);
        ratos_ = printer_.lookup_object("ratos");
        gcode_move_ = printer_.lookup_as<GCodeMove>("gcode_move");
        next_transform_ = gcode_move_->set_move_transform(this, true);
    }

    // R/named_offsets.py:128-140. The base test is registry().find while the registry is not ready (connect runs before ready): the base table holds the
    // commands registered with when_not_ready, as base_gcode_handlers does.
    std::optional<ph::gc::Entry> override_command(const std::string& cmd, const char* owner, bool when_not_ready) {
        GCodeDispatch& gcode = printer_.gcode();
        const bool is_base = gcode.registry().find(cmd) != nullptr;
        if (is_base != when_not_ready)
            throw ConfigError(cmd + " is " + (is_base ? "" : "not ") + "a base (aka 'when-not-ready') gcode handler, this is not expected. " + name_ + " cannot be enabled.");
        std::optional<ph::gc::Entry> original = gcode.take_command(cmd);
        if (!original) throw ConfigError(cmd + " command is not registered, " + name_ + " cannot be enabled.");
        gcode.register_command(cmd, owner, shell_handler(owner, 4), when_not_ready, original->help);
        return original;
    }

    Printer& printer_;
    std::string name_;
    std::shared_ptr<GCodeMove> gcode_move_;
    ModulePtr ratos_;
    MoveTransform* next_transform_ = nullptr;
    std::array<double, 4> combined_offset_{0.0, 0.0, 0.0, 0.0};   // ZERO_OFFSET: nothing sets an offset inside the cut
    std::optional<ph::gc::Entry> original_save_gcode_state_, original_restore_gcode_state_, original_get_position_;   // the handlers the commands took over
};

}  // namespace

ModulePtr make_named_offsets(Printer& printer, Config& config) { return std::make_shared<NamedOffsetManager>(printer, config); }

}  // namespace ph::kc
