// SPDX-License-Identifier: GPL-3.0-only
// kjinja runtime additions for the macro runtime: compile once / render many, and step and depth limits.
// Includes the engine only through kjinja.h.
#pragma once
#include <kjinja/kjinja.h>

#include <memory>
#include <string>

// One counter set per render (or shared across renders by the caller). 0 means unlimited.
// steps: calls of the statement::execute wrapper; depth: wrapper calls currently active.
using KjLimits = jinja::exec_limits;

inline constexpr const char* kKjStepLimitMsg = "template step limit exceeded";
inline constexpr const char* kKjDepthLimitMsg = "template depth limit exceeded";
inline constexpr const char* kKjAbortMsg = "template render aborted";

class KjTemplate {
public:
    // Throws std::runtime_error carrying the lexer or parser message.
    static KjTemplate compile(const std::string& name, const std::string& source);
    const std::string& name() const { return name_; }
    const std::string& source() const { return source_; }

private:
    friend KjResult kj_render(const KjTemplate& t, const jinja::value& globals, KjLimits* limits);
    std::string name_;
    std::string source_;
    std::shared_ptr<const jinja::program> prog_;
};

// Same behaviour and never-throws guarantee as the string overload. `limits` may be null.
KjResult kj_render(const KjTemplate& t, const jinja::value& globals, KjLimits* limits = nullptr);

// Python copy.deepcopy for template values. Arrays, tuples and plain objects are copied recursively
// (object keys are copied too, key order is kept); ints, floats, strings, bools, none, functions and any
// object that is a subclass of the engine's object type (lazy views) are shared; a null value stays null.
jinja::value kj_deepcopy(const jinja::value& v);

// Python repr() of a value (thin wrapper over the engine's value_to_string_repr).
std::string kj_repr(const jinja::value& v);
