// SPDX-License-Identifier: GPL-3.0-only
// Out-of-line constructors of the exception hierarchy (contract 4.1).
#include <ph/kc/errors.h>
#include <utility>

namespace ph::kc {

EnumerationError::EnumerationError(std::string what, std::string e, std::string v)
    : ProtocolError(what), enum_name(std::move(e)), enum_value(std::move(v)) {}

// Python's str(DripModeEndSignal()) is empty
DripModeEndSignal::DripModeEndSignal() : KcError(std::string()) {}

NotPortedError::NotPortedError(const std::string& site_, int plan_) : KcError(site_ + ": plan " + std::to_string(plan_)), site(site_), plan(plan_) {}

}  // namespace ph::kc
