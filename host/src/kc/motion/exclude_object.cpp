// SPDX-License-Identifier: GPL-3.0-only
// ExcludeObject (contract 6.2, N.12): K/extras/exclude_object.py:11-302. See exclude_object_impl.h.
#include "exclude_object_impl.h"
#include "py_json.h"
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/step.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/pynum.h>
#include <ph/kc/units/gcode_move.h>
#include <ph/kc/units/toolhead.h>
#include <ph/kc/units/tuning_tower.h>
#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

namespace {

constexpr const char* kStartHelp = "Marks the beginning the current object as labeled";   // K/extras/exclude_object.py:195-196 (two literals joined)
constexpr const char* kEndHelp = "Marks the end the current object";                      // :204
constexpr const char* kExcludeHelp = "Cancel moves inside a specified objects";           // :218
constexpr const char* kDefineHelp = "Provides a summary of an object";                    // :245

// the truth value of gcmd.get(name, None) (:220-221, 247): a present, non-empty raw string; "0" is true, only an absent value or "" is false
bool raw_truthy(const std::optional<std::string>& v) { return v.has_value() && !v->empty(); }

// " ".join(items)
std::string join_space(const std::vector<std::string>& items) {
    std::string out;
    for (size_t i = 0; i < items.size(); i++) out += (i == 0 ? "" : " ") + items[i];
    return out;
}

}  // namespace

// K/extras/exclude_object.py:12-36
ExcludeObject::ExcludeObject(Config& config) : printer_(config.get_printer()) {
    GCodeDispatch& gcode = printer_.gcode();
    printer_.load_as<GCodeMove>(config, "gcode_move", lbl::ExcludeObjectInit);
    printer_.register_event_handler("klippy:connect", lbl::ExcludeObjectHandleConnect, [this](const EventArgs&) { handle_connect(); });
    printer_.register_event_handler("virtual_sdcard:reset_file", lbl::ExcludeObjectResetFile, [this](const EventArgs&) { reset_file(); });
    reset_state();
    // :197-202
    gcode.register_command("EXCLUDE_OBJECT_START", lbl::ExcludeObjectCmdEXCLUDEOBJECTSTART, [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        const std::string name = ph::gc::py_upper_ascii(gcmd.get("NAME"));
        const std::vector<StatusVal>& objs = objects_.items();
        if (!std::any_of(objs.begin(), objs.end(), [&name](const StatusVal& obj) { return obj.find("name")->as_str() == name; })) {
            StatusVal definition = StatusVal::dict();
            definition.set("name", StatusVal::str(name));
            add_object_definition(std::move(definition));
        }
        current_object_ = name;
        was_excluded_at_start_ = test_in_excluded_region();
        return ph::gc::Step::done();
    }, false, std::string(kStartHelp));
    // :205-216
    gcode.register_command("EXCLUDE_OBJECT_END", lbl::ExcludeObjectCmdEXCLUDEOBJECTEND, [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        if (!current_object_ && next_transform_ != nullptr) {
            gcmd.respond_info("EXCLUDE_OBJECT_END called, but no object is currently active");
            return ph::gc::Step::done();
        }
        const std::optional<std::string> name = gcmd.get_opt("NAME");
        if (name && (!current_object_ || ph::gc::py_upper_ascii(*name) != *current_object_))
            gcmd.respond_info("EXCLUDE_OBJECT_END NAME=" + ph::gc::py_upper_ascii(*name) + " does not match the current object NAME=" +
                              (current_object_ ? *current_object_ : std::string("None")));
        current_object_.reset();
        return ph::gc::Step::done();
    }, false, std::string(kEndHelp));
    // :219-243
    gcode.register_command("EXCLUDE_OBJECT", lbl::ExcludeObjectCmdEXCLUDEOBJECT, [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        const std::optional<std::string> reset = gcmd.get_opt("RESET");
        const std::optional<std::string> current = gcmd.get_opt("CURRENT");
        const std::string name = ph::gc::py_upper_ascii(gcmd.get_opt("NAME").value_or(std::string()));
        if (raw_truthy(reset)) {
            if (!name.empty()) unexclude_object(name);
            else excluded_objects_.clear();
        } else if (!name.empty()) {
            const std::string up = ph::gc::py_upper_ascii(name);
            if (std::find(excluded_objects_.begin(), excluded_objects_.end(), up) == excluded_objects_.end()) exclude_object(up);
        } else if (raw_truthy(current)) {
            if (!current_object_ || current_object_->empty()) throw CommandError("There is no current object to cancel");
            exclude_object(*current_object_);
        } else {
            list_excluded_objects(gcmd);
        }
        return ph::gc::Step::done();
    }, false, std::string(kExcludeHelp));
    // :246-271: {name}, then the remaining raw parameters in command-line order, THEN center and polygon (contract 4.18)
    gcode.register_command("EXCLUDE_OBJECT_DEFINE", lbl::ExcludeObjectCmdEXCLUDEOBJECTDEFINE, [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        const std::optional<std::string> reset = gcmd.get_opt("RESET");
        const std::string name = ph::gc::py_upper_ascii(gcmd.get_opt("NAME").value_or(std::string()));
        if (raw_truthy(reset)) {
            reset_file();
        } else if (!name.empty()) {
            ph::gc::ParamMap parameters = gcmd.params();
            parameters.erase("NAME");
            const std::optional<std::string> center = gcmd.get_opt("CENTER");
            const std::optional<std::string> polygon = gcmd.get_opt("POLYGON");
            parameters.erase("CENTER");
            parameters.erase("POLYGON");
            StatusVal obj = StatusVal::dict();
            obj.set("name", StatusVal::str(ph::gc::py_upper_ascii(name)));
            for (const auto& kv : parameters.items()) obj.set(kv.first, StatusVal::str(kv.second));
            if (center) obj.set("center", py_json_loads("[" + *center + "]"));
            if (polygon) obj.set("polygon", py_json_loads(*polygon));
            add_object_definition(std::move(obj));
        } else {
            list_objects(gcmd);
        }
        return ph::gc::Step::done();
    }, false, std::string(kDefineHelp));
}

// K/extras/exclude_object.py:38-57
void ExcludeObject::register_transform() {
    if (next_transform_ == nullptr) {
        // :40-44: logging.info only (no recorded channel)
        if (printer_.lookup_as<TuningTower>("tuning_tower")->is_active()) return;

        next_transform_ = printer_.lookup_as<GCodeMove>("gcode_move")->set_move_transform(this, true);
        extrusion_offsets_.clear();
        max_position_extruded_ = 0.;
        max_position_excluded_ = 0.;
        extruder_adj_ = 0.;
        initial_extrusion_moves_ = 5;
        last_position_ = {0., 0., 0., 0.};

        get_position();
        last_position_extruded_ = last_position_;
        last_position_excluded_ = last_position_;
    }
}

// K/extras/exclude_object.py:59-60
void ExcludeObject::handle_connect() { toolhead_ = printer_.lookup_object("toolhead"); }

// K/extras/exclude_object.py:62-73
void ExcludeObject::unregister_transform() {
    if (next_transform_ != nullptr) {
        // :64-69: logging.error only (no recorded channel)
        if (printer_.lookup_as<TuningTower>("tuning_tower")->is_active()) return;

        std::shared_ptr<GCodeMove> gcode_move = printer_.lookup_as<GCodeMove>("gcode_move");
        gcode_move->set_move_transform(next_transform_, true);
        next_transform_ = nullptr;
        gcode_move->reset_last_position();
    }
}

// K/extras/exclude_object.py:75-79
void ExcludeObject::reset_state() {
    objects_ = StatusVal::list();
    excluded_objects_.clear();
    current_object_.reset();
    in_excluded_region_ = false;
}

// K/extras/exclude_object.py:81-83
void ExcludeObject::reset_file() {
    reset_state();
    unregister_transform();
}

// K/extras/exclude_object.py:85-92: self.toolhead.get_extruder().get_name() is ToolHead::get_extruder_name (contract 4.11)
std::vector<double>& ExcludeObject::get_extrusion_offsets() {
    const std::string name = printer_.lookup_as<ToolHead>("toolhead")->get_extruder_name();
    auto it = extrusion_offsets_.find(name);
    if (it == extrusion_offsets_.end()) it = extrusion_offsets_.emplace(name, std::vector<double>{0., 0., 0., 0.}).first;
    return it->second;
}

// K/extras/exclude_object.py:94-99
std::vector<double> ExcludeObject::get_position() {
    const std::vector<double>& offset = get_extrusion_offsets();
    const std::vector<double> pos = next_transform_->get_position();
    for (size_t i = 0; i < 4; i++) last_position_[i] = pos[i] + offset[i];
    return last_position_;
}

// K/extras/exclude_object.py:101-142
void ExcludeObject::normal_move(const std::vector<double>& newpos, double speed) {
    std::vector<double>& offset = get_extrusion_offsets();

    // :104-109: the transform tracks a few extrusions to learn the state of the extruder
    if (initial_extrusion_moves_ > 0 && last_position_[3] != newpos[3]) initial_extrusion_moves_ -= 1;

    last_position_ = newpos;
    last_position_extruded_ = last_position_;
    max_position_extruded_ = pynum::py_max(max_position_extruded_, newpos[3]);

    // :115-137: the moves right after leaving an excluded object
    if ((offset[0] != 0 || offset[1] != 0) && (newpos[0] != last_position_excluded_[0] || newpos[1] != last_position_excluded_[1])) {
        offset[0] = 0;
        offset[1] = 0;
        offset[2] = 0;
        offset[3] += extruder_adj_;
        extruder_adj_ = 0;
    }

    if (offset[2] != 0 && newpos[2] != last_position_excluded_[2]) offset[2] = 0;

    if (extruder_adj_ != 0 && newpos[3] != last_position_excluded_[3]) {
        offset[3] += extruder_adj_;
        extruder_adj_ = 0;
    }

    std::vector<double> tx_pos = newpos;
    for (size_t i = 0; i < 4; i++) tx_pos[i] = newpos[i] - offset[i];
    next_transform_->move(tx_pos, speed);
}

// K/extras/exclude_object.py:144-151
void ExcludeObject::ignore_move(const std::vector<double>& newpos, double) {
    std::vector<double>& offset = get_extrusion_offsets();
    for (size_t i = 0; i < 3; i++) offset[i] = newpos[i] - last_position_extruded_[i];
    offset[3] = offset[3] + newpos[3] - last_position_[3];
    last_position_ = newpos;
    last_position_excluded_ = last_position_;
    max_position_excluded_ = pynum::py_max(max_position_excluded_, newpos[3]);
}

// K/extras/exclude_object.py:153-155
void ExcludeObject::move_into_excluded_region(const std::vector<double>& newpos, double speed) {
    in_excluded_region_ = true;
    ignore_move(newpos, speed);
}

// K/extras/exclude_object.py:157-165
void ExcludeObject::move_from_excluded_region(const std::vector<double>& newpos, double speed) {
    in_excluded_region_ = false;

    // :160-164: compensates the retraction differences between the last object printed and the excluded one
    extruder_adj_ = max_position_excluded_ - last_position_excluded_[3] - (max_position_extruded_ - last_position_extruded_[3]);
    normal_move(newpos, speed);
}

// K/extras/exclude_object.py:167-170: inside a cancelled object
bool ExcludeObject::test_in_excluded_region() const {
    return current_object_ && std::find(excluded_objects_.begin(), excluded_objects_.end(), *current_object_) != excluded_objects_.end() &&
           initial_extrusion_moves_ == 0;
}

// K/extras/exclude_object.py:172-178
StatusVal ExcludeObject::get_status(double) {
    StatusVal excluded = StatusVal::list();
    for (const std::string& name : excluded_objects_) excluded.push(StatusVal::str(name));
    StatusVal status = StatusVal::dict();
    status.set("objects", objects_);
    status.set("excluded_objects", std::move(excluded));
    status.set("current_object", current_object_ ? StatusVal::str(*current_object_) : StatusVal::none());
    return status;
}

// K/extras/exclude_object.py:180-193
void ExcludeObject::move(const std::vector<double>& newpos, double speed) {
    const bool move_in_excluded_region = test_in_excluded_region();
    last_speed_ = speed;

    if (move_in_excluded_region) {
        if (in_excluded_region_) ignore_move(newpos, speed);
        else move_into_excluded_region(newpos, speed);
    } else {
        if (in_excluded_region_) move_from_excluded_region(newpos, speed);
        else normal_move(newpos, speed);
    }
}

// K/extras/exclude_object.py:273-275: sorted(objects + [definition], key=name), a stable sort
void ExcludeObject::add_object_definition(StatusVal definition) {
    std::vector<StatusVal> objs = objects_.items();
    objs.push_back(std::move(definition));
    std::stable_sort(objs.begin(), objs.end(),
                     [](const StatusVal& a, const StatusVal& b) { return a.find("name")->as_str() < b.find("name")->as_str(); });
    StatusVal sorted = StatusVal::list();
    for (StatusVal& obj : objs) sorted.push(std::move(obj));
    objects_ = std::move(sorted);
}

// K/extras/exclude_object.py:277-281
void ExcludeObject::exclude_object(const std::string& name) {
    register_transform();
    printer_.gcode().respond_info("Excluding object " + ph::gc::py_upper_ascii(name));
    if (std::find(excluded_objects_.begin(), excluded_objects_.end(), name) == excluded_objects_.end()) {
        excluded_objects_.push_back(name);
        std::sort(excluded_objects_.begin(), excluded_objects_.end());
    }
}

// K/extras/exclude_object.py:283-288
void ExcludeObject::unexclude_object(const std::string& name) {
    printer_.gcode().respond_info("Unexcluding object " + ph::gc::py_upper_ascii(name));
    auto it = std::find(excluded_objects_.begin(), excluded_objects_.end(), name);
    if (it != excluded_objects_.end()) {
        excluded_objects_.erase(it);
        std::sort(excluded_objects_.begin(), excluded_objects_.end());
    }
}

// K/extras/exclude_object.py:290-295
void ExcludeObject::list_objects(const ph::gc::GCodeCommand& gcmd) const {
    std::string object_list;
    if (gcmd.get_opt("JSON").has_value()) {
        object_list = py_json_dumps(objects_);
    } else {
        std::vector<std::string> names;
        for (const StatusVal& obj : objects_.items()) names.push_back(obj.find("name")->as_str());
        object_list = join_space(names);
    }
    gcmd.respond_info("Known objects: " + object_list);
}

// K/extras/exclude_object.py:297-299
void ExcludeObject::list_excluded_objects(const ph::gc::GCodeCommand& gcmd) const {
    gcmd.respond_info("Excluded objects: " + join_space(excluded_objects_));
}

// K/extras/exclude_object.py:301-302
ModulePtr exclude_object_load_config(Printer&, Config& config) { return std::make_shared<ExcludeObject>(config); }

}  // namespace ph::kc
