// SPDX-License-Identifier: GPL-3.0-only
// PrinterSkew (contract 4.17, 6.2, N.12): K/extras/skew_correction.py:19-71, 161-162. The constructor (the stored profiles, the connect handler, the four commands), the
// klippy:connect handler (set_move_transform with force) and get_position (calc_unskew of the next transform: GCodeMove._handle_ready walks the chain through
// reset_last_position, Changes 16 (c)) run in the config phase and are real; move and the command bodies run after the cut and are shells (D2). Private to
// host/src/kc/motion; tests reach it through this header, so every accessor a test names is public here.
#pragma once
#include <map>
#include <string>
#include <vector>
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/gcode_move.h>

namespace ph::kc {

// one stored profile (K/extras/skew_correction.py:50-54)
struct SkewProfile {
    double xy_skew;
    double xz_skew;
    double yz_skew;
};

class PrinterSkew : public Module, public MoveTransform {
public:
    static constexpr const char* kLabel = "PrinterSkew";
    // :20-41 in order: the state, _load_storage (three reads per profile section), the klippy:connect handler, then the four commands
    explicit PrinterSkew(Config& config);
    PrinterSkew(const PrinterSkew&) = delete;                               // the connect handler holds `this`, and gcode_move holds it as a transform
    PrinterSkew& operator=(const PrinterSkew&) = delete;
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return false; }                  // this class has no get_status

    // :42-44: the klippy:connect handler. set_move_transform(this, force=True); the transform it replaced becomes the next transform.
    void handle_connect();
    MoveTransform* next_transform() const { return next_transform_; }
    std::vector<double> get_position() override;                            // :67-68: calc_unskew of the next transform's position
    void move(const std::vector<double>& newpos, double speed) override;    // :69-71: a shell (plan 3)

    const std::map<std::string, SkewProfile>& skew_profiles() const { return skew_profiles_; }
    double xy_factor() const { return xy_factor_; }
    double xz_factor() const { return xz_factor_; }
    double yz_factor() const { return yz_factor_; }

private:
    void load_storage(Config& config);                                      // :45-56
    std::vector<double> calc_unskew(const std::vector<double>& pos) const;  // :62-66

    Printer& printer_;
    std::string name_;
    double xy_factor_ = 0.;
    double xz_factor_ = 0.;
    double yz_factor_ = 0.;
    std::map<std::string, SkewProfile> skew_profiles_;
    MoveTransform* next_transform_ = nullptr;
};

// the table row's load_config (K/extras/skew_correction.py:161-162)
ModulePtr skew_correction_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
