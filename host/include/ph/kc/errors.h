// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <stdexcept>
#include <string>
#include "ph/cfg/wrapper.h"        // ph::cfg::ConfigError
#include "ph/cfg/pins.h"           // ph::cfg::PinError
#include "ph/gcode_rt/command.h"   // ph::gc::ConfigError, ph::gc::CommandError (.text())
namespace ph::kc {
struct KcError : std::runtime_error { using std::runtime_error::runtime_error; };   // base of every class below; no Python counterpart
struct ConfigError : KcError { using KcError::KcError; };      // configfile.error == printer.config_error == config.error; what() == str(e)
struct PinError : KcError { using KcError::KcError; };         // pins.error
struct CommandError : KcError { using KcError::KcError; };     // gcode.CommandError == printer.command_error
struct WebRequestError : CommandError { using CommandError::CommandError; };   // webhooks.WebRequestError(gcode.CommandError): "Path already registered to an endpoint"
struct McuError : KcError { using KcError::KcError; };         // mcu.error
struct StepperError : KcError { using KcError::KcError; };     // stepper.error
struct ProtocolError : KcError { using KcError::KcError; };    // msgproto.error
struct EnumerationError : ProtocolError {                       // msgproto.enumeration_error (get_enum_params)
    std::string enum_name, enum_value;
    EnumerationError(std::string what, std::string e, std::string v);
};
struct DripModeEndSignal : KcError { DripModeEndSignal(); };   // toolhead.DripModeEndSignal; declared now, thrown from plan 3
// A shell of the config phase (D2): what() == site + ": plan " + std::to_string(plan), e.g. "PrinterFan._apply_speed: plan 4".
// site is "<Class.method>" of the Python method it stands for; plan is 3, 4 or 5 (D2).
struct NotPortedError : KcError {
    NotPortedError(const std::string& site, int plan);
    std::string site; int plan;
};
// The boundary (D11): library errors become the kc class with the library's text. FiberKilled and every other type pass through.
template <class F> auto translate_errors(F&& f) -> decltype(f()) {
    try { return f(); }
    catch (const ph::cfg::ConfigError& e) { throw ConfigError(e.what()); }
    catch (const ph::cfg::PinError& e) { throw PinError(e.what()); }
    catch (const ph::gc::ConfigError& e) { throw ConfigError(e.what()); }
    catch (const ph::gc::CommandError& e) { throw CommandError(e.text()); }
}
}  // namespace ph::kc
