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
#include <ph/kc/units/gcode_move.h>
#include <algorithm>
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
        // :202 was_excluded_at_start = _test_in_excluded_region(): B.15 (the value is never read; no object can be excluded before _register_transform exists)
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

// K/extras/exclude_object.py:38-57: B.15
void ExcludeObject::register_transform() { throw NotPortedError("ExcludeObject._register_transform", 3); }

// K/extras/exclude_object.py:59-60
void ExcludeObject::handle_connect() { toolhead_ = printer_.lookup_object("toolhead"); }

// K/extras/exclude_object.py:62-73: the first statement only; B.15 writes the rest (nothing sets next_transform_ before it)
void ExcludeObject::unregister_transform() {
    if (next_transform_ == nullptr) return;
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
