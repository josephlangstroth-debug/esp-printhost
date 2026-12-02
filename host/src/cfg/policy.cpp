// SPDX-License-Identifier: GPL-3.0-only
#include "ph/cfg/policy.h"

#include "ph/cfg/modules.h"
#include "ph/cfg/pyrules.h"

#include <set>
#include <string>
#include <vector>

namespace ph::cfg {

const KindInfo* find_kind(std::string_view section_name) {
    const std::string kind = py_first_word(section_name);
    size_t lo = 0, hi = kind_count();
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        const int c = kind_at(mid).kind.compare(kind);
        if (c == 0) return &kind_at(mid);
        if (c < 0) lo = mid + 1;
        else hi = mid;
    }
    return nullptr;
}

namespace {

struct KindUse {
    std::string kind;
    const SectionRec* first = nullptr;
    size_t count = 0;
    bool profile = false;  // a section "<kind> <name>" exists
};

Sev sev_of(Disp d) {
    switch (d) {
    case Disp::Note: return Sev::Note;
    case Disp::Warn: return Sev::Warn;
    default: return Sev::Block;
    }
}

}  // namespace

void classify(const ConfigStore& config, const Overrides& overrides, LoadReport& report) {
    std::vector<KindUse> uses;
    for (const SectionRec& s : config.sections()) {
        const std::string_view name = config.name_of(s);
        const std::string kind = py_first_word(name);
        KindUse* u = nullptr;
        for (KindUse& k : uses)
            if (k.kind == kind) u = &k;
        if (!u) {
            uses.emplace_back();
            u = &uses.back();
            u->kind = kind;
            u->first = &s;
        }
        u->count++;
        if (py_strip(name).size() > kind.size()) u->profile = true;  // "<kind> <name>"
    }
    size_t unreviewed = 0;
    for (const KindUse& u : uses) {
        const KindInfo* row = find_kind(u.kind);
        const std::string_view first_name = config.name_of(*u.first);
        auto waiver = overrides.waived.find(u.kind);
        const bool waived = waiver != overrides.waived.end();
        const std::string head = "[host] " + u.kind + " (" + std::to_string(u.count) + " sections): ";
        Diag d;
        d.where = u.first->origin;
        d.section = std::string(first_name);
        d.waived = waived;
        Sev sev = Sev::Block;
        if (!row) {
            d.sev = Sev::Block;
            d.code = "section.unlisted";
            d.text = head + "no entry in the unimplemented-sections table";
        } else {
            if (!row->reviewed) unreviewed++;
            Disp disp = row->disp;
            if (u.kind == "skew_correction") disp = u.profile ? Disp::BlockPrint : Disp::Warn;
            sev = sev_of(disp);
            d.sev = sev;
            d.code = sev == Sev::Block ? "section.block" : sev == Sev::Warn ? "section.warn" : "section.note";
            d.text = head + std::string(row->reason);
            if (u.kind == "skew_correction" && u.profile) d.text += " (a skew profile section is present)";
        }
        if (d.sev != Sev::Block) d.waived = false;
        report.add(d);
        if (waived) {
            Diag n;
            n.sev = Sev::Note;
            n.code = "override.used";
            n.text = "[host] override used for " + u.kind + ": " + waiver->second;
            n.section = d.section;
            report.add(n);
        }
        if (!row || row->n_options == 0) continue;
        for (const SectionRec& s : config.sections()) {
            if (py_first_word(config.name_of(s)) != u.kind) continue;
            for (const OptionRec& o : s.opts) {
                const std::string_view oname = config.name_of(o);
                for (size_t i = 0; i < row->n_options; i++) {
                    if (row->options[i].option != oname) continue;
                    Diag od;
                    const bool block = row->options[i].disp == Disp::BlockAll || row->options[i].disp == Disp::BlockPrint;
                    od.sev = block ? Sev::Block : Sev::Warn;
                    od.code = block ? "option.block" : "option.warn";
                    od.where = o.origin;
                    od.section = std::string(config.name_of(s));
                    od.option = std::string(oname);
                    od.text = "[host] " + od.section + " option " + od.option + ": " + std::string(row->options[i].reason);
                    od.waived = block && waived;
                    report.add(od);
                }
            }
        }
    }
    Diag r;
    r.sev = Sev::Note;
    r.code = "policy.unreviewed";
    r.text = "[host] " + std::to_string(unreviewed) + " policy rows used by this configuration are unreviewed (owner decision O3)";
    report.add(r);
}

}  // namespace ph::cfg
