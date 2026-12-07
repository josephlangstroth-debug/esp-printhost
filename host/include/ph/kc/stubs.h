// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include <ph/kc/config.h>
#include <ph/kc/module.h>
namespace ph::kc {
enum class ReadKind { Get, GetInt, GetFloat, GetBoolean, GetChoice, GetList, GetLists };
struct StubRead {                         // one getter call of Klipper's constructor, in order
    const char* section;                  // nullptr = the stub's own section; else config.getsection(section) (phantom sections such as resonance_tester)
    const char* option;
    ReadKind kind;
    Dflt dflt;                            // nullopt = required; PyVal::none() = None (an absent option records nothing); a typed literal otherwise (D16)
    std::optional<PyNum> minval, maxval, above, below;
    bool note_valid = true;
    std::vector<std::pair<PyVal, PyVal>> choices;     // GetChoice
    std::vector<std::string> seps; std::optional<int> count; ElemKind elem = ElemKind::Str;   // GetList, GetLists
    bool (*when)(const std::map<std::string, PyVal>& earlier) = nullptr;   // nullptr = always; `earlier` holds this stub's earlier results by option name
};
struct StubSpec {
    const char* module; const char* unit; UnitStatus status;
    std::vector<StubRead> rows;
    // after the rows: loops, the registrations (commands with Klipper's help text, handlers, timers in Klipper's order) and the object; receives the results by option name
    ModulePtr (*finish)(Printer&, Config&, const std::map<std::string, PyVal>&);
};
ModulePtr replay_stub(const StubSpec& spec, Printer& printer, Config& config);   // executes rows in order through Config (so the tracker records what Klipper's module would), then finish
}
