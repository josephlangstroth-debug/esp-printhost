// SPDX-License-Identifier: GPL-3.0-only
// screws_tilt_adjust (K/extras/screws_tilt_adjust.py:11-48; K/extras/probe.py:381-396; F2c 3.16, 6.2, 7.2): a stub. The factory runs the screwN loop and the
// three-screw check through Config itself (StubSpec has no hook before its rows, contract Changes 18b), then replays the four remaining reads and registers
// SCREWS_TILT_CALCULATE. Execution is a shell (plan 3).
#include "../misc/shell.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <ph/kc/stubs.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace ph::kc {
namespace {

class ScrewsTiltAdjust : public Module {
public:
    static constexpr const char* kLabel = "ScrewsTiltAdjust";
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }   // error, max_deviation, results
};

// "screw at %.3f,%.3f" % coord. CPython's %.3f prints every NaN as "nan", C prints a sign-bit NaN as "-nan", so the sign bit of a NaN is cleared first
// ("-nan" passes getfloatlist, and the default name lands in the access tracker, so in configfile's settings)
std::string default_screw_name(double x, double y) {
    x = std::isnan(x) ? std::fabs(x) : x;
    y = std::isnan(y) ? std::fabs(y) : y;
    const int n = std::snprintf(nullptr, 0, "screw at %.3f,%.3f", x, y);
    std::string s(static_cast<size_t>(n) + 1, '\0');
    std::snprintf(&s[0], s.size(), "screw at %.3f,%.3f", x, y);
    s.resize(static_cast<size_t>(n));
    return s;
}

ModulePtr finish_screws_tilt_adjust(Printer& printer, Config&, const std::map<std::string, PyVal>&) {
    printer.gcode().register_command("SCREWS_TILT_CALCULATE", lbl::ScrewsTiltAdjustCmdSCREWSTILTCALCULATE,
                                     shell_handler("ScrewsTiltAdjust.cmd_SCREWS_TILT_CALCULATE", 4), false,
                                     "Tool to help adjust bed leveling "
                                     "screws by calculating the number "
                                     "of turns to level it.");
    return std::make_shared<ScrewsTiltAdjust>();
}

StubSpec screws_tilt_adjust_spec() {
    StubRead thread{};
    thread.option = "screw_thread";
    thread.kind = ReadKind::GetChoice;
    thread.dflt = PyVal::str("CW-M3");
    const char* const keys[] = {"CW-M3", "CCW-M3", "CW-M4", "CCW-M4", "CW-M5", "CCW-M5", "CW-M6", "CCW-M6"};
    int64_t value = 0;
    for (const char* k : keys) thread.choices.emplace_back(PyVal::str(k), PyVal::integer(value++));
    StubRead points{};                                   // ProbePointsHelper reads it only to decide
    points.option = "points";
    points.kind = ReadKind::Get;
    points.dflt = PyVal::none();
    StubRead move_z{};
    move_z.option = "horizontal_move_z";
    move_z.kind = ReadKind::GetFloat;
    move_z.dflt = PyVal::real(5.0);
    StubRead speed{};
    speed.option = "speed";
    speed.kind = ReadKind::GetFloat;
    speed.dflt = PyVal::real(50.0);
    speed.above = PyNum::real(0.0);
    return StubSpec{"screws_tilt_adjust", "stub", UnitStatus::Stub, {thread, points, move_z, speed}, &finish_screws_tilt_adjust};
}

}  // namespace

ModulePtr make_screws_tilt_adjust(Printer& printer, Config& config) {
    static const StubSpec spec = screws_tilt_adjust_spec();
    int screws = 0;
    for (int i = 0; i < 99; i++) {
        const std::string prefix = "screw" + std::to_string(i + 1);
        if (is_none(config.get(prefix, PyVal::none()))) break;
        const PyVal coord = config.getfloatlist(prefix, std::nullopt, ",", 2);
        const std::vector<PyVal>& xy = as_list(coord);
        config.get(prefix + "_name", PyVal::str(default_screw_name(as_real(xy[0]), as_real(xy[1]))));
        screws++;
    }
    if (screws < 3) throw ConfigError("screws_tilt_adjust: Must have at least three screws");
    return replay_stub(spec, printer, config);
}

}  // namespace ph::kc
