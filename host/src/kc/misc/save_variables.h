// SPDX-License-Identifier: GPL-3.0-only
// [save_variables] (K/extras/save_variables.py:10-35; F2c 3.7; contract 6.4 row save_variables): the constructor reads the file through the host's Vfs and
// registers SAVE_VARIABLE; the command body is a shell (plan 4).
#pragma once
#include <string>
#include <vector>
#include "ph/cfg/savevars.h"
#include <ph/kc/module.h>

namespace ph::kc {

class SaveVariables : public Module {
public:
    static constexpr const char* kLabel = "SaveVariables";
    SaveVariables(Printer& printer, Config& config);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    // allVariables in the order of ConfigParser.items('Variables')
    const std::vector<ph::cfg::VarEntry>& variables() const { return variables_; }
private:
    std::string filename_;
    std::vector<ph::cfg::VarEntry> variables_;
};

ModulePtr make_save_variables(Printer& printer, Config& config);   // save_variables.cpp

}  // namespace ph::kc
