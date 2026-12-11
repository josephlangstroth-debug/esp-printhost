// SPDX-License-Identifier: GPL-3.0-only
// McuStepperImpl (contract 4.17, N.2): stepper.MCU_stepper (K/stepper.py:20-234). The constructor, _build_config, the position arithmetic, the kinematics and
// trapq bookkeeping and generate_steps are real (they run inside the cut); set_position, mcu_to_commanded_position (plan 3, MK.2) and get_past_mcu_position (MK.3)
// are real too and no shell remains (contract Changes 33). load_stepper (N.5) is the function PrinterStepper of K/stepper.py:237-290.
#include "stepper_impl.h"
#include "calc.h"
#include "force_move_impl.h"
#include "motion_report_impl.h"
#include "rail_impl.h"
#include "stepper_enable_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/pynum.h>
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>

namespace ph::kc {

namespace {

constexpr double kMinBothEdgeDuration = 0.000000200;   // K/stepper.py:17

// step_pin_params['chip'] is the MCU (K/stepper.py:30): a step pin on any other chip has no create_oid
McuModel* mcu_of(KcPinParams& step_pin) {
    McuModel* mcu = dynamic_cast<McuModel*>(step_pin.chip);
    if (!mcu) throw KcError("Stepper step pin must be on an mcu");
    return mcu;
}

}  // namespace

McuStepperImpl::McuStepperImpl(Printer& printer, const std::string& name, KcPinParams& step_pin, KcPinParams& dir_pin, double rotation_dist,
                               double steps_per_rotation, std::optional<double> step_pulse_duration, bool units_in_radians)
    : printer_(printer),
      name_(name),
      rotation_dist_(rotation_dist),
      steps_per_rotation_(steps_per_rotation),
      step_pulse_duration_(step_pulse_duration),
      units_in_radians_(units_in_radians),
      step_dist_(mcalc::step_dist(rotation_dist, steps_per_rotation)),
      alive_(std::make_shared<Alive>(Alive{this})),
      mcu_(mcu_of(step_pin)),
      oid_(mcu_->create_oid()),
      step_pin_(step_pin.p.pin),
      invert_step_(step_pin.p.invert),
      dir_pin_(dir_pin.p.pin),
      invert_dir_(dir_pin.p.invert),
      orig_invert_dir_(dir_pin.p.invert),
      stepcompress_(static_cast<uint32_t>(oid_)) {
    std::shared_ptr<Alive> alive = alive_;
    mcu_->register_config_callback([alive] { if (alive->self) alive->self->build_config(); });
    if (dir_pin.chip != step_pin.chip) {
        alive_->self = nullptr;                        // the callback stays registered in the MCU: it must not reach this half-built object
        throw ConfigError("Stepper dir pin must be on same mcu as step pin");
    }
    stepcompress_.set_invert_sdir(static_cast<uint32_t>(invert_dir_));
    mcu_->register_stepqueue(&stepcompress_);
    printer_.register_event_handler("klippy:connect", lbl::MCUStepperQueryMcuPosition, [this](const EventArgs&) { query_mcu_position(); });
}

McuStepperImpl::~McuStepperImpl() { alive_->self = nullptr; }

std::string McuStepperImpl::get_name(bool short_name) const {
    static const std::string prefix = "stepper_";
    if (short_name && name_.compare(0, prefix.size(), prefix) == 0) return name_.substr(prefix.size());
    return name_;
}

McuModel& McuStepperImpl::get_mcu() const { return *mcu_; }

void McuStepperImpl::setup_default_pulse_duration(double pulse_duration, bool step_both_edge) {
    if (!step_pulse_duration_) step_pulse_duration_ = pulse_duration;
    req_step_both_edge_ = step_both_edge;
}

std::pair<double, bool> McuStepperImpl::get_pulse_duration() const { return {step_pulse_duration_.value_or(0.0), step_both_edge_}; }

double McuStepperImpl::step_dist() const { return step_dist_; }

int McuStepperImpl::oid() const { return oid_; }

// K/stepper.py:74-105
void McuStepperImpl::build_config() {
    if (!step_pulse_duration_) step_pulse_duration_ = .000002;
    int invert_step = invert_step_;
    std::optional<std::string> sbe_text = mcu_->get_constant("STEPPER_BOTH_EDGE");
    const int64_t sbe = sbe_text ? std::stoll(*sbe_text) : 0;
    if (req_step_both_edge_ && sbe && *step_pulse_duration_ <= kMinBothEdgeDuration) {
        step_both_edge_ = true;                        // optimized step on both edges
        step_pulse_duration_ = 0.;
        invert_step = -1;
    }
    const int64_t step_pulse_ticks = mcu_->seconds_to_clock(*step_pulse_duration_);
    const std::string oid = std::to_string(oid_);
    mcu_->add_config_cmd("config_stepper oid=" + oid + " step_pin=" + step_pin_ + " dir_pin=" + dir_pin_ + " invert_step=" + std::to_string(invert_step) +
                         " step_pulse_ticks=" + std::to_string(step_pulse_ticks));
    mcu_->add_config_cmd("reset_step_clock oid=" + oid + " clock=0", false, true);
    const uint32_t step_cmd_tag = mcu_->lookup_command("queue_step oid=%c interval=%u count=%hu add=%hi").msgtag();
    const uint32_t dir_cmd_tag = mcu_->lookup_command("set_next_step_dir oid=%c dir=%c").msgtag();
    reset_cmd_tag_ = mcu_->lookup_command("reset_step_clock oid=%c clock=%u").msgtag();
    get_position_cmd_.emplace(mcu_->lookup_query_command("stepper_get_position oid=%c", "stepper_position oid=%c pos=%i", oid_));
    const int64_t max_error_ticks = mcu_->seconds_to_clock(mcu_->get_max_stepper_error());
    stepcompress_.fill(static_cast<uint32_t>(max_error_ticks), static_cast<int32_t>(step_cmd_tag), static_cast<int32_t>(dir_cmd_tag));
}

// K/stepper.py:188-189: a file-output MCU returns at once; the live query (plan 5) is not ported
void McuStepperImpl::query_mcu_position() {
    if (mcu_->is_fileoutput()) return;
    throw NotPortedError(lbl::MCUStepperQueryMcuPosition, 5);
}

chelper::StepperKinematics& McuStepperImpl::kinematics() const {
    if (!sk_) throw KcError("MCU_stepper '" + name_ + "' has no stepper kinematics yet");
    return *sk_;
}

void McuStepperImpl::setup_itersolve_cartesian(char axis) {
    set_stepper_kinematics(std::make_unique<chelper::StepperKinematics>(chelper::StepperKinematics::cartesian(axis)));
}

void McuStepperImpl::setup_itersolve_extruder() {
    set_stepper_kinematics(std::make_unique<chelper::StepperKinematics>(chelper::StepperKinematics::extruder()));
}

chelper::StepperKinematics* McuStepperImpl::get_stepper_kinematics() { return sk_; }

// K/stepper.py:167-176
chelper::StepperKinematics* McuStepperImpl::install(chelper::StepperKinematics* sk) {
    chelper::StepperKinematics* old_sk = sk_;
    int64_t mcu_pos = 0;
    if (old_sk) mcu_pos = get_mcu_position();
    sk_ = sk;
    sk_->set_stepcompress(&stepcompress_, step_dist_);
    set_trapq(trapq_);
    set_mcu_position(mcu_pos);
    return old_sk;
}

chelper::StepperKinematics* McuStepperImpl::set_stepper_kinematics(std::unique_ptr<chelper::StepperKinematics> sk) {
    chelper::StepperKinematics* raw = sk.get();
    kinematics_.push_back(std::move(sk));
    return install(raw);
}

chelper::StepperKinematics* McuStepperImpl::set_stepper_kinematics(chelper::StepperKinematics* already_owned) {
    const bool owned = std::any_of(kinematics_.begin(), kinematics_.end(), [&](const auto& k) { return k.get() == already_owned; });
    if (!owned) throw std::logic_error("set_stepper_kinematics: the kinematics is not owned by this stepper");
    return install(already_owned);
}

chelper::Trapq* McuStepperImpl::get_trapq() const { return trapq_; }

// K/stepper.py:206-213
chelper::Trapq* McuStepperImpl::set_trapq(chelper::Trapq* tq) {
    kinematics().set_trapq(tq);
    chelper::Trapq* old_tq = trapq_;
    trapq_ = tq;
    return old_tq;
}

void McuStepperImpl::add_active_callback(std::function<void(double)> cb) { active_callbacks_.push_back(std::move(cb)); }

size_t McuStepperImpl::active_callback_count() const { return active_callbacks_.size(); }

// K/stepper.py:215-229
void McuStepperImpl::generate_steps(double flush_time) {
    if (!active_callbacks_.empty()) {
        const double ret = kinematics().check_active(flush_time);
        if (ret != 0.) {
            std::vector<std::function<void(double)>> cbs = std::move(active_callbacks_);
            active_callbacks_.clear();
            for (const auto& cb : cbs) cb(ret);
        }
    }
    if (kinematics().generate_steps(flush_time) != 0) throw StepperError("Internal error in stepcompress");
}

// K/stepper.py:144-148
double McuStepperImpl::get_commanded_position() const { return kinematics().commanded_pos(); }

// K/stepper.py:149-156
int64_t McuStepperImpl::get_mcu_position(std::optional<double> cmd_pos) const {
    const double cmd = cmd_pos ? *cmd_pos : get_commanded_position();
    const double mcu_pos_dist = cmd + mcu_position_offset_;
    const double mcu_pos = pynum::py_div(mcu_pos_dist, step_dist_);
    if (mcu_pos >= 0.) return pynum::py_int(mcu_pos + 0.5);
    return pynum::py_int(mcu_pos - 0.5);
}

// K/stepper.py:157-159
void McuStepperImpl::set_mcu_position(int64_t mcu_pos) {
    const double mcu_pos_dist = static_cast<double>(mcu_pos) * step_dist_;
    mcu_position_offset_ = mcu_pos_dist - get_commanded_position();
}

// K/stepper.py:132-137
void McuStepperImpl::set_position(const std::vector<double>& coord) {
    const int64_t mcu_pos = get_mcu_position();
    kinematics().set_position(coord.at(0), coord.at(1), coord.at(2));
    set_mcu_position(mcu_pos);
}

// K/stepper.py:152-156: the clock of print_time, then stepcompress_find_past_position (the int64_t that int(pos) keeps; a trigger time is positive, so the
// clock is never negative here)
int64_t McuStepperImpl::get_past_mcu_position(double print_time) {
    const int64_t clock = mcu_->print_time_to_clock(print_time);
    return stepcompress_.find_past_position(static_cast<uint64_t>(clock));
}

// K/stepper.py:157-158
double McuStepperImpl::mcu_to_commanded_position(int64_t mcu_pos) { return static_cast<double>(mcu_pos) * step_dist_ - mcu_position_offset_; }

namespace {

// K/stepper.py:268-290 parse_step_distance(config, units_in_radians, note_valid=True): (rotation_dist, steps_per_rotation)
std::pair<double, double> parse_step_distance(Config& config, bool units_in_radians) {
    double rotation_dist;
    if (units_in_radians) {
        rotation_dist = 2. * 3.141592653589793;
        config.get("gear_ratio");                      // required in the radian form (stepper.py:278)
    } else {
        rotation_dist = as_real(config.getfloat("rotation_distance", std::nullopt, {}, {}, PyNum::real(0.)));
    }
    const int64_t microsteps = as_int(config.getint("microsteps", std::nullopt, PyNum::integer(1)));
    const int64_t full_steps = as_int(config.getint("full_steps_per_rotation", Dflt(PyVal::integer(200)), PyNum::integer(1)));
    if (full_steps % 4) throw ConfigError("full_steps_per_rotation invalid in section '" + config.get_name() + "'");
    // parse_gear_ratio (stepper.py:260-266): the absent option records the tuple ()
    const PyVal gear_ratio = config.getlists("gear_ratio", Dflt(PyVal::tuple({})), {":", ","}, 2, ElemKind::Float);
    return {rotation_dist, mcalc::steps_per_rotation(config.get_name(), full_steps, microsteps, mcalc::gear_ratio_product(gear_ratio))};
}

}  // namespace

// K/stepper.py:237-257
std::shared_ptr<McuStepperImpl> load_stepper(Printer& printer, Config& config, bool units_in_radians) {
    const std::string name = config.get_name();
    ChipRegistry& ppins = printer.pins();
    KcPinParams& step_pin_params = ppins.lookup_pin(as_str(config.get("step_pin")), true);
    KcPinParams& dir_pin_params = ppins.lookup_pin(as_str(config.get("dir_pin")), true);
    const std::pair<double, double> step = parse_step_distance(config, units_in_radians);
    const PyVal pulse = config.getfloat("step_pulse_duration", Dflt(PyVal::none()), PyNum::real(0.), PyNum::real(.001));
    std::optional<double> step_pulse_duration;
    if (!is_none(pulse)) step_pulse_duration = as_real(pulse);
    auto mcu_stepper = std::make_shared<McuStepperImpl>(printer, name, step_pin_params, dir_pin_params, step.first, step.second, step_pulse_duration, units_in_radians);
    // the helper modules, in this order (stepper.py:254-256)
    printer.load_as<StepperEnableImpl>(config, "stepper_enable", lbl::PrinterStepper)->register_stepper(config, *mcu_stepper);
    printer.load_as<ForceMoveImpl>(config, "force_move", lbl::PrinterStepper)->register_stepper(config, *mcu_stepper);
    printer.load_as<PrinterMotionReport>(config, "motion_report", lbl::PrinterStepper)->register_stepper(config, *mcu_stepper);
    return mcu_stepper;
}

// ---- plan 3 (contract 4.17, 4.11, mvk): the runtime bodies (MK.2-MK.5 replaced every NotPortedError stub of T0.7 here) ----

// K/stepper.py:128-131
double McuStepperImpl::calc_position_from_coord(const std::vector<double>& coord) { return kinematics().calc_position_from_coord(coord.at(0), coord.at(1), coord.at(2)); }

// K/stepper.py:231-234
bool McuStepperImpl::is_active_axis(char axis) { return kinematics().is_active_axis(axis) != 0; }

// K/stepper.py:61-63
bool McuStepperImpl::units_in_radians() const { return units_in_radians_; }

// K/stepper.py:106-107
int McuStepperImpl::get_oid() const { return oid_; }

// K/stepper.py:112-117: the position before the change, the new step distance, set_stepper_kinematics of the current kinematics (its result unused),
// then that position restored. Tape: two itersolve_get_commanded_pos, itersolve_set_stepcompress, itersolve_set_trapq, two itersolve_get_commanded_pos.
void McuStepperImpl::set_rotation_distance(double rotation_dist) {
    const int64_t mcu_pos = get_mcu_position();
    rotation_dist_ = rotation_dist;
    step_dist_ = mcalc::step_dist(rotation_dist, steps_per_rotation_);
    install(sk_);
    set_mcu_position(mcu_pos);
}

// K/stepper.py:110-111 (the second member is int64_t by contract 4.17, Changes 33; the only caller ignores it)
std::pair<double, int64_t> McuStepperImpl::get_rotation_distance() const { return {rotation_dist_, static_cast<int64_t>(steps_per_rotation_)}; }

// K/stepper.py:120-127: no change, no call; otherwise stepcompress_set_invert_sdir, then the event with the stepper (contract 4.10, Changes 127)
void McuStepperImpl::set_dir_inverted(bool invert_dir) {
    if (invert_dir == (invert_dir_ != 0)) return;
    invert_dir_ = invert_dir ? 1 : 0;
    stepcompress_.set_invert_sdir(static_cast<uint32_t>(invert_dir_));
    EventArgs args;
    args.object = static_cast<McuStepper*>(this);
    printer_.send_event("stepper:set_dir_inverted", args);
}

// K/stepper.py:118-119
std::pair<bool, bool> McuStepperImpl::get_dir_inverted() const { return {invert_dir_ != 0, orig_invert_dir_ != 0}; }

// F2 0.10: a kinematics the stepper does not own (K/stepper.py:167-176 with ForceMove's shared one, K/extras/force_move.py:80-92); it is not kept in
// kinematics_, so the owned one comes back through set_stepper_kinematics(already_owned) and a borrowed one is never adopted there
chelper::StepperKinematics* McuStepperImpl::set_stepper_kinematics_borrowed(chelper::StepperKinematics& sk) { return install(&sk); }

}  // namespace ph::kc
