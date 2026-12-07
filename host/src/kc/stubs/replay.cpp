// SPDX-License-Identifier: GPL-3.0-only
// The schema-replay engine of the stubs (contract 4.15, D13; F2c 6): runs the getter calls of Klipper's constructor in order through Config, so that the
// access tracker records what the Python module would, then hands the results to the stub's finish function.
#include <ph/kc/stubs.h>
#include <ph/kc/errors.h>
#include <map>
#include <string>

namespace ph::kc {

namespace {

// one getter call of a row; `c` is the section the row reads (the stub's own, or a phantom one)
PyVal read_row(Config& c, const StubRead& row) {
    switch (row.kind) {
    case ReadKind::Get:
        return c.get(row.option, row.dflt, row.note_valid);
    case ReadKind::GetInt:
        return c.getint(row.option, row.dflt, row.minval, row.maxval, row.note_valid);
    case ReadKind::GetFloat:
        return c.getfloat(row.option, row.dflt, row.minval, row.maxval, row.above, row.below, row.note_valid);
    case ReadKind::GetBoolean:
        return c.getboolean(row.option, row.dflt, row.note_valid);
    case ReadKind::GetChoice:
        return c.getchoice(row.option, row.choices, row.dflt, row.note_valid);
    case ReadKind::GetList:
        return c.getlist(row.option, row.dflt, row.seps.empty() ? std::string(",") : row.seps[0], row.count, row.note_valid);
    case ReadKind::GetLists:
        return c.getlists(row.option, row.dflt, row.seps, row.count, row.elem, row.note_valid);
    }
    throw KcError("replay_stub: unknown read kind");
}

}  // namespace

ModulePtr replay_stub(const StubSpec& spec, Printer& printer, Config& config) {
    std::map<std::string, PyVal> results;   // by option name, last value wins
    for (const StubRead& row : spec.rows) {
        if (row.when && !row.when(results)) continue;
        PyVal v;
        if (row.section) {
            Config phantom = config.getsection(row.section);
            v = read_row(phantom, row);
        } else {
            v = read_row(config, row);
        }
        results[row.option] = std::move(v);
    }
    return spec.finish(printer, config, results);
}

}  // namespace ph::kc
