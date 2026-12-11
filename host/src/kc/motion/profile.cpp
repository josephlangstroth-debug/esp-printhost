// SPDX-License-Identifier: GPL-3.0-only
// ProfileManager of K/extras/bed_mesh.py:1728-1816, the run phase (contract 3.1, msh; B.17): save_profile, load_profile, remove_profile and the body of the
// BED_MESH_PROFILE command. The constructor (the stored profiles, the registration) runs in the config phase and lives in bed_mesh.cpp. See bed_mesh_impl.h.
#include "bed_mesh_impl.h"
#include "ph/cfg/pyrules.h"
#include <ph/kc/configfile.h>
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

namespace {

// "%.6f" % p: C formats a real as Python does once a NaN has lost its sign bit (Python prints 'nan' for every NaN, glibc's printf '-nan' for a NaN with
// the sign bit)
std::string fmt6(double p) {
    if (std::isnan(p)) p = std::fabs(p);
    char buf[400];
    std::snprintf(buf, sizeof buf, "%.6f", p);
    return buf;
}

}  // namespace

// :1728-1766
void ProfileManager::save_profile(const std::string& prof_name) {
    const std::shared_ptr<ZMesh> z_mesh = bedmesh_.z_mesh();   // held, as Python holds its reference across the yields
    if (z_mesh == nullptr) {
        printer_.gcode().respond_info("Unable to save to profile [" + prof_name + "], the bed has not been probed");
        return;
    }
    // Note: get_probed_matrix() can take several ms, but is reactor-yielding.
    Matrix probed_matrix = z_mesh->get_probed_matrix();
    MeshParamList mesh_params = z_mesh->get_mesh_params();
    ConfigFileObject& configfile = printer_.configfile();
    const std::string cfg_name = name_ + " " + prof_name;
    // set params
    std::string z_values;
    std::vector<std::string> rows;
    for (const std::vector<double>& line : probed_matrix) {
        std::string row = "  ";
        for (size_t i = 0; i < line.size(); i++) row += (i == 0 ? "" : ", ") + fmt6(line[i]);
        rows.push_back(row);
        bedmesh_.yield();
    }
    std::string joined;
    for (size_t i = 0; i < rows.size(); i++) joined += (i == 0 ? "" : "\n") + rows[i];
    z_values += "\n" + joined;
    configfile.set(cfg_name, "version", PyVal::integer(kVersion));
    configfile.set(cfg_name, "points", PyVal::str(z_values));
    for (const auto& [key, value] : mesh_params) {
        configfile.set(cfg_name, key, value);
        bedmesh_.yield();
    }
    // save copy in local storage; ensure any profiles returned as status remain immutable (a copy of the list; an existing name keeps its slot)
    std::vector<std::pair<std::string, Profile>> profiles = profiles_;
    Profile profile{std::move(probed_matrix), std::move(mesh_params)};
    bool replaced = false;
    for (auto& entry : profiles) {
        if (entry.first == prof_name) {
            entry.second = std::move(profile);
            replaced = true;
            break;
        }
    }
    if (!replaced) profiles.emplace_back(prof_name, std::move(profile));
    profiles_ = std::move(profiles);
    // Note: update_status() can take several ms, but is reactor-yielding.
    bedmesh_.update_status();
    printer_.gcode().respond_info("Bed Mesh state has been saved to profile [" + prof_name +
                                  "]\nfor the current session.  The SAVE_CONFIG command will\nupdate the printer config file and restart the printer.");
}

// :1767-1779
void ProfileManager::load_profile(const std::string& prof_name) {
    const Profile* found = nullptr;
    for (const auto& entry : profiles_) {
        if (entry.first == prof_name) {
            found = &entry.second;
            break;
        }
    }
    if (found == nullptr) throw CommandError("bed_mesh: Unknown profile [" + prof_name + "]");
    const Profile profile = *found;   // the yields of build_mesh never see a later change of profiles_
    auto z_mesh = std::make_shared<ZMesh>(profile.mesh_params, prof_name, [this] { bedmesh_.yield(); });
    try {
        z_mesh->build_mesh(profile.points);
    } catch (const BedMeshError& e) {
        throw CommandError(e.what());
    }
    bedmesh_.set_mesh(z_mesh);
}

// :1780-1794
void ProfileManager::remove_profile(const std::string& prof_name) {
    size_t idx = 0;
    while (idx < profiles_.size() && profiles_[idx].first != prof_name) idx++;
    if (idx < profiles_.size()) {
        printer_.configfile().remove_section("bed_mesh " + prof_name);
        std::vector<std::pair<std::string, Profile>> profiles = profiles_;
        profiles.erase(profiles.begin() + static_cast<std::ptrdiff_t>(idx));
        profiles_ = std::move(profiles);
        bedmesh_.update_status();
        printer_.gcode().respond_info("Profile [" + prof_name +
                                      "] removed from storage for this session.\nThe SAVE_CONFIG command will update the printer\nconfiguration and restart the printer");
    } else {
        printer_.gcode().respond_info("No profile named [" + prof_name + "] to remove");
    }
}

// :1796-1816: LOAD, SAVE and REMOVE in that order; the first present one acts
void ProfileManager::cmd_BED_MESH_PROFILE(const ph::gc::GCodeCommand& gcmd) {
    static const char* const kKeys[] = {"LOAD", "SAVE", "REMOVE"};
    for (const char* key : kKeys) {
        const std::optional<std::string> name = gcmd.get_opt(key);
        if (!name) continue;
        if (ph::cfg::py_strip(*name).empty()) throw CommandError(std::string("Value for parameter '") + key + "' must be specified");
        const std::string k(key);
        if (*name == "default" && k == "SAVE") gcmd.respond_info("Profile 'default' is reserved, please choose another profile name.");
        else if (k == "LOAD") load_profile(*name);
        else if (k == "SAVE") save_profile(*name);
        else remove_profile(*name);
        return;
    }
    gcmd.respond_info("Invalid syntax '" + gcmd.commandline() + "'");
}

}  // namespace ph::kc
