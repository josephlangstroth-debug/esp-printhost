// SPDX-License-Identifier: GPL-3.0-only
// Diagnostics of the configuration loader (design 5.2, plus `inexact`, plan P7).
#pragma once
#include "ph/cfg/store.h"

#include <string>
#include <utility>
#include <vector>

namespace ph::cfg {

enum class Sev { Error, Block, Warn, Note };

struct Diag {
    Sev sev = Sev::Error;
    std::string code;          // "file.open", "include.missing", "parse.errors", "ph-limit-depth", ...
    std::string klipper_text;  // Python's text; empty for host-only codes
    std::string text;          // equals klipper_text for Klipper-class codes; "[host] ..." otherwise
    Origin where;
    std::string section, option;
    bool klipper_first = false;
    bool inexact = false;      // the text contains a repr of non-ASCII that is not exact (plan decision 3)
    bool waived = false;       // a Block that an Overrides entry waives (Task 12); it stays in the report
};

struct LoadReport {
    std::vector<Diag> diags;
    // The first Error with a non-empty klipper_text, in add order, gets klipper_first.
    void add(Diag d) {
        if (d.sev == Sev::Error && !d.klipper_text.empty() && klipper_first() == nullptr) d.klipper_first = true;
        else d.klipper_first = false;
        diags.push_back(std::move(d));
    }
    bool loaded() const {
        for (const Diag& d : diags)
            if (d.sev == Sev::Error) return false;
        return true;
    }
    // No Error, and every Block is waived (Task 12, design 11.2).
    bool startable() const {
        for (const Diag& d : diags) {
            if (d.sev == Sev::Error) return false;
            if (d.sev == Sev::Block && !d.waived) return false;
        }
        return true;
    }
    const Diag* klipper_first() const {
        for (const Diag& d : diags)
            if (d.klipper_first) return &d;
        return nullptr;
    }
};

}  // namespace ph::cfg
