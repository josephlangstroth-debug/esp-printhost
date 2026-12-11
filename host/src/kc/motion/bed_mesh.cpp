// SPDX-License-Identifier: GPL-3.0-only
// BedMesh and its helpers (contract 6.2, N.13): K/extras/bed_mesh.py:19-90, 93-303, 339-825, 846-990, 1215-1223, 1294-1302, 1676-1714. See bed_mesh_impl.h.
#include "bed_mesh_impl.h"
#include "motion_shell.h"
#include "probe_impl.h"
#include "py_json.h"
#include "ph/cfg/pyrules.h"
#include "ph/gcode_rt/py_num.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_args.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/pynum.h>
#include <ph/kc/status.h>
#include <ph/kc/units/webhooks.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

// :24-26 PEP 485 isclose() (contract 4.15: the module's formula, never py_isclose)
bool bed_mesh_isclose(double a, double b, double rel_tol, double abs_tol) {
    return std::fabs(a - b) <= pynum::py_max(rel_tol * pynum::py_max(std::fabs(a), std::fabs(b)), abs_tol);
}

namespace {

constexpr const char* kCalibrateHelp = "Perform Mesh Bed Leveling";                            // K/extras/bed_mesh.py:667
constexpr const char* kProfileHelp = "Bed Mesh Persistent Storage management";                 // :1795
constexpr const char* kOutputHelp = "Retrieve interpolated grid of probed z-points";           // :266
constexpr const char* kMapHelp = "Serialize mesh and output to terminal";                      // :276
constexpr const char* kClearHelp = "Clear the Mesh so no z-adjustment is made";                // :287
constexpr const char* kOffsetHelp = "Add X/Y offsets to the mesh lookup";                      // :290

// the kind of each read of a stored profile (PROFILE_OPTIONS, :9-13)
enum class OptKind { Real, Int, Text };
struct ProfileOption {
    const char* key;
    OptKind kind;
};
constexpr ProfileOption kProfileOptions[] = {{"min_x", OptKind::Real}, {"max_x", OptKind::Real}, {"min_y", OptKind::Real}, {"max_y", OptKind::Real},
                                             {"x_count", OptKind::Int}, {"y_count", OptKind::Int}, {"mesh_x_pps", OptKind::Int}, {"mesh_y_pps", OptKind::Int},
                                             {"algo", OptKind::Text}, {"tension", OptKind::Real}};

// :30-34: a coordinate within the region of min_c and max_c (the chained comparisons of Python)
bool within(const Point2& coord, const Point2& min_c, const Point2& max_c, double tol = 0.0) {
    return (max_c.first + tol) >= coord.first && coord.first >= (min_c.first - tol) && (max_c.second + tol) >= coord.second && coord.second >= (min_c.second - tol);
}

// the text of Python's "%.2f"
std::string fmt2(double v) {
    char buf[400];
    std::snprintf(buf, sizeof buf, "%.2f", v);
    return buf;
}

// an argument of a "%f"-family format as Python's %-formatting sees it: Python prints 'nan' for every NaN, glibc's printf '-nan' for a NaN with the sign
// bit, so a NaN loses its sign bit; any other value passes unchanged
double py_fmt_arg(double x) { return std::isnan(x) ? std::fabs(x) : x; }
template <class T> T py_fmt_arg(T v) { return v; }

// "<fmt>" % (x,) of one real ("%.4f", "%.2f"): C formats a real as Python does once a NaN has lost its sign bit (py_fmt_arg)
std::string fmt_real(const char* fmt, double x) {
    x = py_fmt_arg(x);
    const int n = std::snprintf(nullptr, 0, fmt, x);
    std::string s(static_cast<size_t>(n), '\0');
    std::snprintf(&s[0], s.size() + 1, fmt, x);
    return s;
}

// the status and JSON trees of BedMesh, defined with update_status below
StatusVal matrix_status(const Matrix& m);
StatusVal param_status(const char* site, const std::string& key, const PyVal& v);

// :35-36
double constrain(double val, double min_val, double max_val) { return pynum::py_min(max_val, pynum::py_max(min_val, val)); }

// params[key] of the mesh_params dict: a missing key is Python's KeyError, whose text is the repr of the key
const PyVal& mesh_param(const MeshParamList& params, const char* key) {
    for (const auto& kv : params)
        if (kv.first == key) return kv.second;
    throw std::out_of_range(std::string("'") + key + "'");
}

// Python's repr of [x, y] and of [[x, y], [x, y]]
std::string repr_point(const Point2& p) { return "[" + PyVal::real(p.first).repr() + ", " + PyVal::real(p.second).repr() + "]"; }
std::string repr_region(const Point2& c1, const Point2& c3) { return "[" + repr_point(c1) + ", " + repr_point(c3) + "]"; }

// the two numbers of a getfloatlist(count=2) result
Point2 to_point(const PyVal& v) {
    const std::vector<PyVal>& l = as_list(v);
    return Point2(as_real(l.at(0)), as_real(l.at(1)));
}

// str.strip() then str.lower() for the ASCII text of an option
std::string strip_lower(const std::string& s) {
    const char* ws = " \t\n\r\f\v";
    const std::string::size_type b = s.find_first_not_of(ws);
    if (b == std::string::npos) return std::string();
    const std::string::size_type e = s.find_last_not_of(ws);
    std::string out = s.substr(b, e - b + 1);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return out;
}

// the first reads of ProbeManager.__init__ (:849 and :853)
double read_scan_overshoot(Config& config) { return as_real(config.getfloat("scan_overshoot", Dflt(PyVal::integer(0)), PyNum::real(1.))); }

std::optional<Point2> read_zero_ref_pos(Config& config) {
    const PyVal v = config.getfloatlist("zero_reference_position", Dflt(PyVal::none()), ",", 2);
    if (is_none(v)) return std::nullopt;
    return to_point(v);
}

// Python's str.split(','): every piece, empty ones included ("" gives one empty piece)
std::vector<std::string> split_commas(const std::string& s) {
    std::vector<std::string> out;
    std::string::size_type start = 0;
    for (;;) {
        const std::string::size_type comma = s.find(',', start);
        if (comma == std::string::npos) break;
        out.push_back(s.substr(start, comma - start));
        start = comma + 1;
    }
    out.push_back(s.substr(start));
    return out;
}

// "<fmt>" % (args...) for %d of an int, %f-family of a real and %s of a C string: C formats these as Python does once a NaN has lost its sign bit
// (py_fmt_arg)
template <class... Args> std::string py_format(const char* fmt, Args... args) {
    const int n = std::snprintf(nullptr, 0, fmt, py_fmt_arg(args)...);
    std::string s(static_cast<size_t>(n), '\0');
    std::snprintf(&s[0], s.size() + 1, fmt, py_fmt_arg(args)...);
    return s;
}

// :1686-1700: the rows of a `points` list
std::vector<std::vector<double>> to_rows(const PyVal& v) {
    std::vector<std::vector<double>> rows;
    for (const PyVal& row : as_list(v)) {
        std::vector<double> r;
        for (const PyVal& x : as_list(row)) r.push_back(as_real(x));
        rows.push_back(std::move(r));
    }
    return rows;
}

// :490-494: a coordinate of an exclude_object polygon point (json.loads gives an Int or a Float); Python's arithmetic and compares read it as a real.
// point[0] and point[1] of a point that is not a list is std::logic_error, of a shorter list std::out_of_range (Python's TypeError and IndexError)
double polygon_coord(const StatusVal& point, size_t i) {
    const StatusVal& v = point.items().at(i);
    return v.kind() == StatusVal::Kind::Int ? static_cast<double>(v.as_int()) : v.as_real();
}

// min(list) and max(list) of reals (:497-498): a left fold in which the earlier element wins a tie; an empty list is Python's ValueError
double list_min(const std::vector<double>& v) {
    if (v.empty()) throw pynum::PyError(pynum::PyError::Kind::Value, "min() arg is an empty sequence");
    double m = v[0];
    for (size_t k = 1; k < v.size(); k++) m = pynum::py_min(m, v[k]);
    return m;
}
double list_max(const std::vector<double>& v) {
    if (v.empty()) throw pynum::PyError(pynum::PyError::Kind::Value, "max() arg is an empty sequence");
    double m = v[0];
    for (size_t k = 1; k < v.size(); k++) m = pynum::py_max(m, v[k]);
    return m;
}

// str() of a pair of reals: Python's tuple "(a, b)" and list "[a, b]", repr per element
std::string py_str_pair(const char* open, double a, double b, const char* close) {
    return std::string(open) + ph::gc::py_float_repr(a) + ", " + ph::gc::py_float_repr(b) + close;
}

}  // namespace

// K/extras/bed_mesh.py:42-60
std::pair<int, int> parse_config_pair(Config& config, const char* option, int def, std::optional<int> minval, std::optional<int> maxval) {
    const PyVal v = config.getintlist(option, Dflt(PyVal::tuple({PyVal::integer(def), PyVal::integer(def)})));
    const std::vector<PyVal>& l = as_list(v);
    std::pair<int, int> pair;
    if (l.size() == 2) {
        pair = {static_cast<int>(as_int(l[0])), static_cast<int>(as_int(l[1]))};
    } else {
        if (l.size() != 1) throw ConfigError(std::string("bed_mesh: malformed '") + option + "' value: " + as_str(config.get(option)));
        pair = {static_cast<int>(as_int(l[0])), static_cast<int>(as_int(l[0]))};
    }
    if (minval && (pair.first < *minval || pair.second < *minval))
        throw ConfigError(std::string("Option '") + option + "' in section bed_mesh must have a minimum of " + std::to_string(*minval));
    if (maxval && (pair.first > *maxval || pair.second > *maxval))
        throw ConfigError(std::string("Option '") + option + "' in section bed_mesh must have a maximum of " + std::to_string(*maxval));
    return pair;
}

// K/extras/bed_mesh.py:62-81: the bare except of :64-67 turns every failure of the read and of int() into the one text; the bounds are checked on the int64
// values of py_int and the pair is then narrowed to int
std::pair<int, int> parse_gcmd_pair(const ph::gc::GCodeCommand& gcmd, const char* name, std::optional<int> minval, std::optional<int> maxval) {
    const std::string unable = std::string("Unable to parse parameter '") + name + "'";
    const std::optional<std::string> raw = gcmd.get_opt(name);
    if (!raw) throw CommandError(unable);
    std::vector<int64_t> items;
    for (const std::string& v : split_commas(*raw)) {
        int64_t item = 0;
        if (!ph::gc::py_int(ph::gc::py_strip(v), item)) throw CommandError(unable);
        items.push_back(item);
    }
    if (items.size() != 2) {
        if (items.size() != 1) throw CommandError(unable);
        items = {items[0], items[0]};
    }
    if (minval && (items[0] < *minval || items[1] < *minval))
        throw CommandError(std::string("Parameter '") + name + "' must have a minimum of " + std::to_string(*minval));
    if (maxval && (items[0] > *maxval || items[1] > *maxval))
        throw CommandError(std::string("Parameter '") + name + "' must have a maximum of " + std::to_string(*maxval));
    return {static_cast<int>(items[0]), static_cast<int>(items[1])};
}

// K/extras/bed_mesh.py:83-89: a failed real conversion (py_float) and a count other than two (the 2-tuple unpack) are caught by the bare except
Point2 parse_gcmd_coord(const ph::gc::GCodeCommand& gcmd, const char* name) {
    const std::string unable = std::string("Unable to parse parameter '") + name + "'";
    const std::optional<std::string> raw = gcmd.get_opt(name);
    if (!raw) throw CommandError(unable);
    std::vector<double> items;
    for (const std::string& v : split_commas(*raw)) {
        double item = 0.;
        if (!ph::gc::py_float(ph::gc::py_strip(v), item)) throw CommandError(unable);
        items.push_back(item);
    }
    if (items.size() != 2) throw CommandError(unable);
    return Point2(items[0], items[1]);
}

// K/extras/bed_mesh.py:1217-1221
RapidScanHelper::RapidScanHelper(Config& config)
    : speed(as_real(config.getfloat("speed", Dflt(PyVal::real(50.)), {}, {}, PyNum::real(0.)))),
      scan_height(as_real(config.getfloat("horizontal_move_z", Dflt(PyVal::real(5.))))) {}

// K/extras/bed_mesh.py:1223-1262 (D34: needs atan, sin and cos; no plan 3 scenario reaches it)
void RapidScanHelper::perform_rapid_scan(const ph::gc::GCodeCommand&) { throw NotPortedError("RapidScanHelper.perform_rapid_scan", 4); }

// K/extras/bed_mesh.py:846-864: cfg_overshoot and zero_ref_pos are read before the helpers, in the Python order of the member declarations
ProbeManager::ProbeManager(Config& config, const OrigParams& orig_config)
    : printer_(config.get_printer()),
      cfg_overshoot_(read_scan_overshoot(config)),
      orig_config_(orig_config),
      overshoot_(cfg_overshoot_),
      zero_ref_pos_(read_zero_ref_pos(config)),
      is_round_(orig_config.radius.has_value()),
      probe_helper_(config, std::vector<Point2>{}),
      rapid_scan_helper_(config) {
    probe_helper_.use_xy_offsets(true);
    init_faulty_regions(config);
}

// K/extras/bed_mesh.py:865-913: faulty_region_<n>_min until the first absent one, each with its required _max
void ProbeManager::init_faulty_regions(Config& config) {
    for (int i = 1; i < 100; i++) {
        const PyVal start_v = config.getfloatlist("faulty_region_" + std::to_string(i) + "_min", Dflt(PyVal::none()), ",", 2);
        if (is_none(start_v)) break;
        const PyVal end_v = config.getfloatlist("faulty_region_" + std::to_string(i) + "_max", std::nullopt, ",", 2);
        const Point2 start = to_point(start_v);
        const Point2 end = to_point(end_v);
        // Validate the corners. If necessary reorganize them: c1 = min point, c3 = max point
        const Point2 c1(pynum::py_min(start.first, end.first), pynum::py_min(start.second, end.second));
        const Point2 c3(pynum::py_max(start.first, end.first), pynum::py_max(start.second, end.second));
        const Point2 c2(c1.first, c3.second);
        const Point2 c4(c3.first, c1.second);
        // Check for overlapping regions
        for (size_t j = 0; j < faulty_regions_.size(); j++) {
            const Point2& prev_c1 = faulty_regions_[j].first;
            const Point2& prev_c3 = faulty_regions_[j].second;
            const Point2 prev_c2(prev_c1.first, prev_c3.second);
            const Point2 prev_c4(prev_c3.first, prev_c1.second);
            // Validate that no existing corner is within the new region
            for (const Point2& coord : {prev_c1, prev_c2, prev_c3, prev_c4}) {
                if (within(coord, c1, c3))
                    throw ConfigError("bed_mesh: Existing faulty_region_" + std::to_string(j + 1) + " " + repr_region(prev_c1, prev_c3) +
                                      " overlaps added faulty_region_" + std::to_string(i) + " " + repr_region(c1, c3));
            }
            // Validate that no new corner is within an existing region
            for (const Point2& coord : {c1, c2, c3, c4}) {
                if (within(coord, prev_c1, prev_c3))
                    throw ConfigError("bed_mesh: Added faulty_region_" + std::to_string(i) + " " + repr_region(c1, c3) + " overlaps existing faulty_region_" +
                                      std::to_string(j + 1) + " " + repr_region(prev_c1, prev_c3));
            }
        }
        faulty_regions_.emplace_back(c1, c3);
    }
}

// K/extras/bed_mesh.py:903-913. Python binds the helper's finalize in the constructor; it is bound here, at the call (contract 4.17: plan 2's constructor stays).
void ProbeManager::start_probe(const ph::gc::GCodeCommand& gcmd) {
    const std::string method = ph::cfg::ascii_lower(gcmd.get_opt("METHOD").value_or("automatic"));
    bool can_scan = false;
    if (printer_.lookup_object("probe", nullptr)) {
        const StatusVal st = printer_.lookup_as<PrinterProbe>("probe")->get_status(0.);
        const StatusVal* name = st.find("name");
        const std::string probe_name = name ? name->as_str() : std::string();
        can_scan = probe_name.rfind("probe_eddy_current", 0) == 0;   // str.startswith
    }
    if (method == "rapid_scan" && can_scan) {
        rapid_scan_helper_.perform_rapid_scan(gcmd);
    } else {
        if (!finalize_) throw KcError("ProbeManager.start_probe: no finalize callback");
        probe_helper_.set_finalize_callback([this](const std::vector<double>& offsets, const std::vector<std::vector<double>>& positions) {
            finalize_(offsets, positions);
            return false;
        });
        probe_helper_.start_probe(gcmd);
    }
}

// K/extras/bed_mesh.py:924-987
void ProbeManager::generate_points(const MeshParams& mesh_config, Point2 mesh_min, Point2 mesh_max, std::optional<double> radius, std::optional<Point2> origin,
                                   const std::string& probe_method) {
    const int x_cnt = mesh_config.x_count;
    const int y_cnt = mesh_config.y_count;
    double min_x = mesh_min.first;
    double min_y = mesh_min.second;
    double max_x = mesh_max.first;
    double max_y = mesh_max.second;
    double x_dist = (max_x - min_x) / (x_cnt - 1);
    double y_dist = (max_y - min_y) / (y_cnt - 1);
    // floor distances down to next hundredth
    x_dist = std::floor(x_dist * 100) / 100;
    y_dist = std::floor(y_dist * 100) / 100;
    if (x_dist < 1. || y_dist < 1.) throw BedMeshError("bed_mesh: min/max points too close together");

    if (radius) {
        // round bed, min/max needs to be recalculated
        y_dist = x_dist;
        const double new_r = static_cast<double>(x_cnt / 2) * x_dist;
        min_x = min_y = -new_r;
        max_x = max_y = new_r;
    } else {
        // rectangular bed, only re-calc max_x
        max_x = min_x + x_dist * (x_cnt - 1);
    }
    double pos_y = min_y;
    std::vector<Point2> points;
    for (int i = 0; i < y_cnt; i++) {
        for (int j = 0; j < x_cnt; j++) {
            double pos_x;
            if (i % 2 == 0) pos_x = min_x + j * x_dist;   // move in positive directon
            else pos_x = max_x - j * x_dist;              // move in negative direction
            if (!radius) {
                // rectangular bed, append
                points.emplace_back(pos_x, pos_y);
            } else {
                // round bed, check distance from origin
                const double dist_from_origin = pynum::py_sqrt(pos_x * pos_x + pos_y * pos_y);
                if (dist_from_origin <= *radius) points.emplace_back(origin.value().first + pos_x, origin.value().second + pos_y);
            }
        }
        pos_y += y_dist;
    }
    if (!zero_ref_pos_ || probe_method == "manual") zref_mode_ = ZrefMode::Disabled;   // Zero Reference Disabled
    else if (within(*zero_ref_pos_, mesh_min, mesh_max)) zref_mode_ = ZrefMode::InMesh;   // Zero Reference position within mesh
    else zref_mode_ = ZrefMode::Probe;                                             // Zero Reference position outside of mesh
    base_points_ = std::move(points);
    substitutes_.clear();
    // adjust overshoot
    const double og_min_x = orig_config_.mesh_min.first;
    const double og_max_x = orig_config_.mesh_max.first;
    const double add_ovs = pynum::py_min(pynum::py_max(0., min_x - og_min_x), pynum::py_max(0., og_max_x - max_x));
    overshoot_ = cfg_overshoot_ + std::floor(add_ovs);
    process_faulty_regions(Point2(min_x, min_y), Point2(max_x, max_y), radius);
    probe_helper_.update_probe_points(get_std_path(), 3);
}

// K/extras/bed_mesh.py:989-1041
void ProbeManager::process_faulty_regions(Point2 min_pt, Point2 max_pt, std::optional<double> radius) {
    if (faulty_regions_.empty()) return;
    // Cannot probe a reference within a faulty region
    if (zref_mode_ == ZrefMode::Probe) {
        for (const auto& region : faulty_regions_) {
            if (within(*zero_ref_pos_, region.first, region.second))
                throw BedMeshError("bed_mesh: Cannot probe zero reference position at (" + fmt2(zero_ref_pos_->first) + ", " + fmt2(zero_ref_pos_->second) +
                                   ") as it is located within a faulty region. Check the value for option 'zero_reference_position'");
        }
    }
    // Check to see if any points fall within faulty regions
    if (base_points_.empty()) throw std::out_of_range("list index out of range");   // Python: base_points[0]
    double last_y = base_points_[0].second;
    bool is_reversed = false;
    for (size_t i = 0; i < base_points_.size(); i++) {
        const Point2 coord = base_points_[i];
        if (!bed_mesh_isclose(coord.second, last_y)) is_reversed = !is_reversed;
        last_y = coord.second;
        std::vector<Point2> adj_coords;
        for (const auto& region : faulty_regions_) {
            const Point2& min_c = region.first;
            const Point2& max_c = region.second;
            if (within(coord, min_c, max_c, .00001)) {
                // Point lies within a faulty region
                adj_coords = {Point2(min_c.first, coord.second), Point2(coord.first, min_c.second), Point2(coord.first, max_c.second),
                              Point2(max_c.first, coord.second)};
                if (is_reversed) std::swap(adj_coords[0], adj_coords[3]);   // Swap first and last points for zig-zag pattern
                break;
            }
        }
        if (adj_coords.empty()) continue;   // coord is not located within a faulty region
        std::vector<Point2> valid_coords;
        for (const Point2& ac : adj_coords) {
            // make sure that coordinates are within the mesh boundary
            if (!radius) {
                if (within(ac, min_pt, max_pt, .000001)) valid_coords.push_back(ac);
            } else {
                const double dist_from_origin = pynum::py_sqrt(ac.first * ac.first + ac.second * ac.second);
                if (dist_from_origin <= *radius) valid_coords.push_back(ac);
            }
        }
        if (valid_coords.empty()) throw BedMeshError("bed_mesh: Unable to generate coordinates for faulty region at index: " + std::to_string(i));
        substitutes_[static_cast<int>(i)] = std::move(valid_coords);
    }
}

// K/extras/bed_mesh.py:1046-1057
std::vector<Point2> ProbeManager::get_std_path() const {
    std::vector<Point2> path;
    for (size_t idx = 0; idx < base_points_.size(); idx++) {
        auto sub = substitutes_.find(static_cast<int>(idx));
        if (sub != substitutes_.end()) path.insert(path.end(), sub->second.begin(), sub->second.end());
        else path.push_back(base_points_[idx]);
    }
    if (zref_mode_ == ZrefMode::Probe) path.push_back(*zero_ref_pos_);
    return path;
}

// K/extras/bed_mesh.py:339-363
BedMeshCalibrate::BedMeshCalibrate(Config& config, BedMesh& bedmesh)
    : printer_(config.get_printer()), bedmesh_(bedmesh), adaptive_margin_(as_real(config.getfloat("adaptive_margin", Dflt(PyVal::real(0.0))))) {
    init_mesh_config(config);
    probe_mgr_.emplace(config, orig_config_);
    probe_mgr_->set_finalize([this](const std::vector<double>& o, const Matrix& p) { probe_finalize(o, p); });
    try {
        probe_mgr_->generate_points(mesh_config_, mesh_min_, mesh_max_, radius_, origin_);
    } catch (const BedMeshError& e) {
        throw ConfigError(e.what());
    }
    // :668-677: the name check comes before set_mesh(None); a BedMeshError of update_config is gcmd.error(str(e))
    config.get_printer().gcode().register_command("BED_MESH_CALIBRATE", lbl::BedMeshCalibrateCmdBEDMESHCALIBRATE, [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        profile_name_ = gcmd.get_opt("PROFILE").value_or("default");
        if (ph::gc::py_strip(*profile_name_).empty()) throw CommandError("Value for parameter 'PROFILE' must be specified");
        bedmesh_.set_mesh(nullptr);
        try {
            update_config(gcmd);
        } catch (const BedMeshError& e) {
            throw CommandError(e.what());
        }
        probe_mgr_->start_probe(gcmd);
        return ph::gc::Step::done();
    }, false, std::string(kCalibrateHelp));
}

// K/extras/bed_mesh.py:372-401
void BedMeshCalibrate::print_generated_points(const PrintFn& print, bool force) {
    double x_offset = 0.;
    double y_offset = 0.;
    if (printer_.lookup_object("probe", nullptr)) {
        const ProbeOffsetsHelper& offsets = printer_.lookup_as<PrinterProbe>("probe")->probe_offsets();
        x_offset = offsets.x_offset;
        y_offset = offsets.y_offset;
    }
    const std::vector<Point2>& points = probe_mgr_->get_base_points();
    if (force || bedmesh_.log_points()) {
        print("bed_mesh: generated points\nIndex |  Tool Adjusted  |   Probe");
        for (size_t i = 0; i < points.size(); i++) {
            const double x = points[i].first;
            const double y = points[i].second;
            if (!force && bedmesh_.log_points_truncate() && static_cast<int64_t>(i) == bedmesh_.log_points_truncate()) {
                print("  (truncated, increase [bed_mesh] log_points_truncate to see more)");
                break;
            }
            const std::string adj_pt = py_format("(%.1f, %.1f)", x - x_offset, y - y_offset);
            const std::string mesh_pt = py_format("(%.1f, %.1f)", x, y);
            print(py_format("  %-4d| %-16s| %s", static_cast<int>(i), adj_pt.c_str(), mesh_pt.c_str()));
        }
    }
    const std::optional<Point2>& zero_ref_pos = probe_mgr_->get_zero_ref_pos();
    if (zero_ref_pos) print(py_format("bed_mesh: zero_reference_position is (%.2f, %.2f)", zero_ref_pos->first, zero_ref_pos->second));
    const std::map<int, std::vector<Point2>>& substitutes = probe_mgr_->get_substitutes();
    if (!substitutes.empty()) {
        print("bed_mesh: faulty region points");
        for (const auto& [i, v] : substitutes) {
            const Point2& pt = points.at(static_cast<size_t>(i));
            // repr(v): a list of (x, y) tuples of reals
            std::string rv = "[";
            for (size_t k = 0; k < v.size(); k++)
                rv += (k == 0 ? "(" : ", (") + ph::gc::py_float_repr(v[k].first) + ", " + ph::gc::py_float_repr(v[k].second) + ")";
            rv += "]";
            print(py_format("%d (%.2f, %.2f), substituted points: %s", i, pt.first, pt.second, rv.c_str()));
        }
    }
}

// K/extras/bed_mesh.py:475-583
bool BedMeshCalibrate::set_adaptive_mesh(const ph::gc::GCodeCommand& gcmd) {
    if (!gcmd.get_int_or("ADAPTIVE", 0)) return false;
    const ModulePtr exclude_objects = printer_.lookup_object("exclude_object", nullptr);
    if (!exclude_objects) {
        gcmd.respond_info("Exclude objects not enabled. Using full mesh...");
        return false;
    }
    // get_status() with the default eventtime None: ExcludeObject's status ignores it
    const StatusVal status = exclude_objects->get_status(0.);
    const StatusVal* found = status.find("objects");
    const StatusVal objects = found != nullptr ? *found : StatusVal::list();
    if (objects.items().empty()) return false;
    const double margin = gcmd.get_float_or("ADAPTIVE_MARGIN", adaptive_margin_);

    // List all exclude_object points by axis and iterate over
    // all polygon points, and pick the min and max or each axis
    std::vector<double> list_of_xs;
    std::vector<double> list_of_ys;
    gcmd.respond_info("Found " + std::to_string(objects.items().size()) + " objects");
    for (const StatusVal& obj : objects.items()) {
        const StatusVal* polygon = obj.find("polygon");
        if (polygon == nullptr) throw std::out_of_range("KeyError: 'polygon'");   // obj["polygon"] of an object defined without POLYGON
        for (const StatusVal& point : polygon->items()) {
            list_of_xs.push_back(polygon_coord(point, 0));
            list_of_ys.push_back(polygon_coord(point, 1));
        }
    }

    // Define bounds of adaptive mesh area
    const Point2 mesh_min(list_min(list_of_xs), list_min(list_of_ys));
    const Point2 mesh_max(list_max(list_of_xs), list_max(list_of_ys));
    Point2 adjusted_mesh_min(mesh_min.first - margin, mesh_min.second - margin);
    Point2 adjusted_mesh_max(mesh_max.first + margin, mesh_max.second + margin);

    // Force margin to respect original mesh bounds
    adjusted_mesh_min.first = pynum::py_max(adjusted_mesh_min.first, orig_config_.mesh_min.first);
    adjusted_mesh_min.second = pynum::py_max(adjusted_mesh_min.second, orig_config_.mesh_min.second);
    adjusted_mesh_max.first = pynum::py_min(adjusted_mesh_max.first, orig_config_.mesh_max.first);
    adjusted_mesh_max.second = pynum::py_min(adjusted_mesh_max.second, orig_config_.mesh_max.second);

    std::pair<double, double> adjusted_mesh_size(adjusted_mesh_max.first - adjusted_mesh_min.first, adjusted_mesh_max.second - adjusted_mesh_min.second);

    // Compute a ratio between the adapted and original sizes
    const std::pair<double, double> ratio(pynum::py_div(adjusted_mesh_size.first, orig_config_.mesh_max.first - orig_config_.mesh_min.first),
                                          pynum::py_div(adjusted_mesh_size.second, orig_config_.mesh_max.second - orig_config_.mesh_min.second));

    // the original bounds are tuples, the adapted ones lists
    gcmd.respond_info("Original mesh bounds: (" + py_str_pair("(", orig_config_.mesh_min.first, orig_config_.mesh_min.second, ")") + "," +
                      py_str_pair("(", orig_config_.mesh_max.first, orig_config_.mesh_max.second, ")") + ")");
    gcmd.respond_info("Original probe count: (" + std::to_string(mesh_config_.x_count) + "," + std::to_string(mesh_config_.y_count) + ")");
    gcmd.respond_info("Adapted mesh bounds: (" + py_str_pair("[", adjusted_mesh_min.first, adjusted_mesh_min.second, "]") + "," +
                      py_str_pair("[", adjusted_mesh_max.first, adjusted_mesh_max.second, "]") + ")");
    gcmd.respond_info("Ratio: " + py_str_pair("(", ratio.first, ratio.second, ")"));

    int64_t new_x_probe_count = pynum::py_int(std::ceil(mesh_config_.x_count * ratio.first));
    int64_t new_y_probe_count = pynum::py_int(std::ceil(mesh_config_.y_count * ratio.second));

    // There is one case, where we may have to adjust the probe counts:
    // axis0 < 4 and axis1 > 6 (see _verify_algorithm).
    int64_t min_num_of_probes = 3;
    if (std::max(new_x_probe_count, new_y_probe_count) > 6 && std::min(new_x_probe_count, new_y_probe_count) < 4) min_num_of_probes = 4;

    new_x_probe_count = std::max(min_num_of_probes, new_x_probe_count);
    new_y_probe_count = std::max(min_num_of_probes, new_y_probe_count);

    gcmd.respond_info("Adapted probe count: (" + std::to_string(new_x_probe_count) + "," + std::to_string(new_y_probe_count) + ")");

    // If the adapted mesh size is too small, adjust it to something
    // useful.
    adjusted_mesh_size = std::pair<double, double>(pynum::py_max(adjusted_mesh_size.first, static_cast<double>(new_x_probe_count)),
                                                   pynum::py_max(adjusted_mesh_size.second, static_cast<double>(new_y_probe_count)));

    if (radius_) {
        const double adapted_radius = pynum::py_sqrt(pynum::py_pow2(adjusted_mesh_size.first) + pynum::py_pow2(adjusted_mesh_size.second)) / 2;
        const Point2 adapted_origin(adjusted_mesh_min.first + (adjusted_mesh_size.first / 2), adjusted_mesh_min.second + (adjusted_mesh_size.second / 2));
        const double to_adapted_origin = pynum::py_sqrt(pynum::py_pow2(adapted_origin.first) + pynum::py_pow2(adapted_origin.second));
        // If the adapted mesh size is smaller than the default/full
        // mesh, adjust the parameters. Otherwise, just do the full mesh.
        if (adapted_radius + to_adapted_origin < *radius_) {
            radius_ = adapted_radius;
            origin_ = adapted_origin;
            mesh_min_ = Point2(-*radius_, -*radius_);
            mesh_max_ = Point2(*radius_, *radius_);
            int64_t new_probe_count = std::max(new_x_probe_count, new_y_probe_count);
            // Adaptive meshes require odd number of points
            new_probe_count += 1 - pynum::py_mod_i(new_probe_count, 2);
            mesh_config_.x_count = mesh_config_.y_count = static_cast<int>(new_probe_count);
        }
    } else {
        mesh_min_ = adjusted_mesh_min;
        mesh_max_ = adjusted_mesh_max;
        mesh_config_.x_count = static_cast<int>(new_x_probe_count);
        mesh_config_.y_count = static_cast<int>(new_y_probe_count);
    }
    profile_name_.reset();
    return true;
}

// K/extras/bed_mesh.py:585-652; the logging.info of the updated configuration is not kept
void BedMeshCalibrate::update_config(const ph::gc::GCodeCommand& gcmd) {
    // reset default configuration
    radius_ = orig_config_.radius;
    origin_ = orig_config_.origin;
    mesh_min_ = orig_config_.mesh_min;
    mesh_max_ = orig_config_.mesh_max;
    mesh_config_ = static_cast<const MeshParams&>(orig_config_);

    const ph::gc::ParamMap& params = gcmd.params();
    bool need_cfg_update = false;
    if (radius_) {
        if (params.find("MESH_RADIUS") != nullptr) {
            double radius = gcmd.get_float("MESH_RADIUS");
            radius = static_cast<double>(pynum::py_int(std::floor(radius * 10))) / 10.;
            radius_ = radius;
            mesh_min_ = Point2(-radius, -radius);
            mesh_max_ = Point2(radius, radius);
            need_cfg_update = true;
        }
        if (params.find("MESH_ORIGIN") != nullptr) {
            origin_ = parse_gcmd_coord(gcmd, "MESH_ORIGIN");
            need_cfg_update = true;
        }
        if (params.find("ROUND_PROBE_COUNT") != nullptr) {
            const int cnt = static_cast<int>(gcmd.get_int("ROUND_PROBE_COUNT", 3));
            mesh_config_.x_count = cnt;
            mesh_config_.y_count = cnt;
            need_cfg_update = true;
        }
    } else {
        if (params.find("MESH_MIN") != nullptr) {
            mesh_min_ = parse_gcmd_coord(gcmd, "MESH_MIN");
            need_cfg_update = true;
        }
        if (params.find("MESH_MAX") != nullptr) {
            mesh_max_ = parse_gcmd_coord(gcmd, "MESH_MAX");
            need_cfg_update = true;
        }
        if (params.find("PROBE_COUNT") != nullptr) {
            const std::pair<int, int> cnt = parse_gcmd_pair(gcmd, "PROBE_COUNT", 3);
            mesh_config_.x_count = cnt.first;
            mesh_config_.y_count = cnt.second;
            need_cfg_update = true;
        }
    }

    if (params.find("MESH_PPS") != nullptr) {
        const std::pair<int, int> pps = parse_gcmd_pair(gcmd, "MESH_PPS", 0);
        mesh_config_.mesh_x_pps = pps.first;
        mesh_config_.mesh_y_pps = pps.second;
        need_cfg_update = true;
    }

    if (params.find("ALGORITHM") != nullptr) {
        mesh_config_.algo = strip_lower(std::string(ph::gc::py_strip(gcmd.get("ALGORITHM"))));
        need_cfg_update = true;
    }

    need_cfg_update |= set_adaptive_mesh(gcmd);
    const std::optional<std::string> method = gcmd.get_opt("METHOD");
    const std::string probe_method = method ? *method : std::string("automatic");

    if (need_cfg_update) {
        verify_algorithm([](const std::string& msg) { throw CommandError(msg); });
        probe_mgr_->generate_points(mesh_config_, mesh_min_, mesh_max_, radius_, origin_, probe_method);
        gcmd.respond_info("Generating new points...");
        print_generated_points([&gcmd](const std::string& msg) { gcmd.respond_info(msg); });
    } else {
        probe_mgr_->generate_points(mesh_config_, mesh_min_, mesh_max_, radius_, origin_, probe_method);
    }
}

namespace {

// str() of a list of rows of reals: Python's "[[a, b], [c]]", repr per element
std::string py_str_matrix(const Matrix& m) {
    std::string s = "[";
    for (size_t i = 0; i < m.size(); i++) {
        s += (i == 0 ? "[" : ", [");
        for (size_t j = 0; j < m[i].size(); j++) s += (j == 0 ? "" : ", ") + ph::gc::py_float_repr(m[i][j]);
        s += "]";
    }
    return s + "]";
}

// Python's v[a:b] for 0 <= a, b: both ends clamped to the list, empty when a >= b
Matrix py_slice(const Matrix& v, size_t a, size_t b) {
    a = std::min(a, v.size());
    b = std::min(b, v.size());
    if (a >= b) return Matrix();
    return Matrix(v.begin() + static_cast<std::ptrdiff_t>(a), v.begin() + static_cast<std::ptrdiff_t>(b));
}

double coord_of(const Point2& p, int axis) { return axis == 0 ? p.first : p.second; }

// min(points, key=lambda p: p[axis])[axis] and max(...) (:695-700): an element replaces the kept one only when its key is strictly smaller (larger), so the
// first of equal keys wins; no point is Python's ValueError
double key_min(const std::vector<Point2>& pts, int axis) {
    if (pts.empty()) throw pynum::PyError(pynum::PyError::Kind::Value, "min() arg is an empty sequence");
    double m = coord_of(pts[0], axis);
    for (size_t k = 1; k < pts.size(); k++)
        if (coord_of(pts[k], axis) < m) m = coord_of(pts[k], axis);
    return m;
}
double key_max(const std::vector<Point2>& pts, int axis) {
    if (pts.empty()) throw pynum::PyError(pynum::PyError::Kind::Value, "max() arg is an empty sequence");
    double m = coord_of(pts[0], axis);
    for (size_t k = 1; k < pts.size(); k++)
        if (coord_of(pts[k], axis) > m) m = coord_of(pts[k], axis);
    return m;
}

}  // namespace

// K/extras/bed_mesh.py:364-366
void BedMeshCalibrate::reactor_yield() { bedmesh_.yield(); }

// K/extras/bed_mesh.py:367-371
void BedMeshCalibrate::reactor_yield_interval(size_t i, size_t interval) {
    if (i % interval == interval - 1) bedmesh_.yield();
}

// K/extras/bed_mesh.py:678-825; the logging.info lines and _dump_points (:826-844, logging only) are not kept
void BedMeshCalibrate::probe_finalize(const std::vector<double>& offsets, const Matrix& raw_positions) {
    double z_offset = offsets.at(2);
    Matrix positions;
    for (size_t i = 0; i < raw_positions.size(); i++) {
        reactor_yield_interval(i, 500);
        const std::vector<double>& p = raw_positions[i];
        positions.push_back({pynum::py_round(p.at(0), 2), pynum::py_round(p.at(1), 2), p.at(2)});
    }

    reactor_yield();

    if (probe_mgr_->get_zero_ref_mode() == ZrefMode::Probe) {
        if (positions.empty()) throw std::out_of_range("pop from empty list");
        const std::vector<double> ref_pos = positions.back();
        positions.pop_back();
        z_offset = ref_pos.at(2);
    }

    const std::vector<Point2>& base_points = probe_mgr_->get_base_points();
    MeshParamList params = {{"x_count", PyVal::integer(mesh_config_.x_count)},       {"y_count", PyVal::integer(mesh_config_.y_count)},
                            {"mesh_x_pps", PyVal::integer(mesh_config_.mesh_x_pps)}, {"mesh_y_pps", PyVal::integer(mesh_config_.mesh_y_pps)},
                            {"algo", PyVal::str(mesh_config_.algo)},                 {"tension", PyVal::real(mesh_config_.tension)}};
    params.emplace_back("min_x", PyVal::real(key_min(base_points, 0)));
    params.emplace_back("max_x", PyVal::real(key_max(base_points, 0)));
    reactor_yield();
    params.emplace_back("min_y", PyVal::real(key_min(base_points, 1)));
    params.emplace_back("max_y", PyVal::real(key_max(base_points, 1)));
    const int64_t x_cnt = mesh_config_.x_count;
    const int64_t y_cnt = mesh_config_.y_count;

    reactor_yield();

    const std::map<int, std::vector<Point2>>& substitutes = probe_mgr_->get_substitutes();
    if (!substitutes.empty()) {
        // Replace substituted points with the original generated point. Its Z Value is the average probed Z of the substituted points.
        Matrix corrected_pts;
        size_t idx_offset = 0;
        size_t start_idx = 0;
        for (const auto& [i, pts] : substitutes) {
            const Point2& bp = base_points.at(static_cast<size_t>(i));
            std::vector<double> fpt = {bp.first - offsets.at(0), bp.second - offsets.at(1)};
            // offset the index to account for additional samples
            const size_t idx = static_cast<size_t>(i) + idx_offset;
            // Add "normal" points
            const Matrix normal = py_slice(positions, start_idx, idx);
            corrected_pts.insert(corrected_pts.end(), normal.begin(), normal.end());
            std::vector<double> zs;
            for (const std::vector<double>& p : py_slice(positions, idx, idx + pts.size())) zs.push_back(p.at(2));
            const double avg_z = pynum::py_sum(zs) / static_cast<double>(pts.size());
            idx_offset += pts.size() - 1;
            start_idx = idx + pts.size();
            fpt.push_back(avg_z);
            corrected_pts.push_back(std::move(fpt));
        }
        const Matrix rest = py_slice(positions, start_idx, positions.size());
        corrected_pts.insert(corrected_pts.end(), rest.begin(), rest.end());
        positions = std::move(corrected_pts);
        reactor_yield();
    }

    // validate length of result
    if (base_points.size() != positions.size())
        throw CommandError("bed_mesh: invalid position list size, generated count: " + std::to_string(base_points.size()) +
                           ", probed count: " + std::to_string(positions.size()));

    Matrix probed_matrix;
    std::vector<double> row;
    Point2 prev_pos = base_points.at(0);
    for (size_t i = 0; i < base_points.size(); i++) {
        const Point2& pos = base_points[i];
        const std::vector<double>& result = positions[i];
        const double z_pos = result.at(2) - z_offset;
        if (!bed_mesh_isclose(pos.second, prev_pos.second, 1e-09, .1)) {
            // y has changed, append row and start new
            probed_matrix.push_back(std::move(row));
            row = std::vector<double>();
        }
        if (pos.first > prev_pos.first) {
            // probed in the positive direction
            row.push_back(z_pos);
        } else {
            // probed in the negative direction
            row.insert(row.begin(), z_pos);
        }
        prev_pos = pos;
        if (i % 500 == 499) reactor_yield();
    }
    // append last row
    probed_matrix.push_back(std::move(row));

    // make sure the y-axis is the correct length
    if (static_cast<int64_t>(probed_matrix.size()) != y_cnt)
        throw CommandError("bed_mesh: Invalid y-axis table length\nProbed table length: " + std::to_string(probed_matrix.size()) + " Probed Table:\n" +
                           py_str_matrix(probed_matrix));

    if (radius_) {
        // round bed, extrapolate probed values to create a square mesh
        for (std::vector<double>& r : probed_matrix) {
            const int64_t row_size = static_cast<int64_t>(r.size());
            if (!(row_size & 1)) {
                // an even number of points in a row shouldn't be possible
                std::string msg = "bed_mesh: incorrect number of points sampled on X\n";
                msg += "Probed Table:\n";
                msg += py_str_matrix(probed_matrix);
                throw CommandError(msg);
            }
            const int64_t buf_cnt = pynum::py_floordiv_i(x_cnt - row_size, 2);
            if (buf_cnt == 0) continue;
            // [row[0]] * buf_cnt and [row[row_size-1]] * buf_cnt: empty for a negative count
            const double left = r[0];
            const double right = r[static_cast<size_t>(row_size - 1)];
            const std::vector<double> left_buffer(static_cast<size_t>(std::max<int64_t>(buf_cnt, 0)), left);
            const std::vector<double> right_buffer(static_cast<size_t>(std::max<int64_t>(buf_cnt, 0)), right);
            r.insert(r.begin(), left_buffer.begin(), left_buffer.end());
            r.insert(r.end(), right_buffer.begin(), right_buffer.end());
        }
    }

    // make sure that the x-axis is the correct length
    for (const std::vector<double>& r : probed_matrix) {
        if (static_cast<int64_t>(r.size()) != x_cnt)
            throw CommandError("bed_mesh: invalid x-axis table length\nProbed table length: " + std::to_string(probed_matrix.size()) + " Probed Table:\n" +
                               py_str_matrix(probed_matrix));
    }

    auto z_mesh = std::make_shared<ZMesh>(params, profile_name_, [this] { bedmesh_.yield(); });
    try {
        z_mesh->build_mesh(probed_matrix);
    } catch (const BedMeshError& e) {
        throw CommandError(e.what());
    }

    if (probe_mgr_->get_zero_ref_mode() == ZrefMode::InMesh) {
        // The reference can be anywhere in the mesh, therefore it is necessary to set the reference after the initial mesh is generated to lookup the
        // correct z value.
        const Point2 zero_ref_pos = probe_mgr_->get_zero_ref_pos().value();
        z_mesh->set_zero_reference(zero_ref_pos.first, zero_ref_pos.second);
    }
    bedmesh_.set_mesh(z_mesh);
    printer_.gcode().respond_info("Mesh Bed Leveling Complete");

    if (profile_name_) bedmesh_.save_profile(*profile_name_);
}

// K/extras/bed_mesh.py:402-438
void BedMeshCalibrate::init_mesh_config(Config& config) {
    int x_cnt;
    int y_cnt;
    double min_x;
    double min_y;
    double max_x;
    double max_y;
    const PyVal radius_v = config.getfloat("mesh_radius", Dflt(PyVal::none()), {}, {}, PyNum::real(0.));
    if (!is_none(radius_v)) {
        radius_ = as_real(radius_v);
        origin_ = to_point(config.getfloatlist("mesh_origin", Dflt(PyVal::tuple({PyVal::real(0.), PyVal::real(0.)})), ",", 2));
        x_cnt = y_cnt = static_cast<int>(as_int(config.getint("round_probe_count", Dflt(PyVal::integer(5)), PyNum::integer(3))));
        // round beds must have an odd number of points along each axis
        if (!(x_cnt & 1)) throw ConfigError("bed_mesh: probe_count must be odd for round beds");
        // radius may have precision to .1mm
        radius_ = std::floor(*radius_ * 10) / 10;
        orig_config_.radius = radius_;
        orig_config_.origin = origin_;
        min_x = min_y = -*radius_;
        max_x = max_y = *radius_;
    } else {
        // rectangular
        const std::pair<int, int> cnt = parse_config_pair(config, "probe_count", 3, 3, std::nullopt);
        x_cnt = cnt.first;
        y_cnt = cnt.second;
        const Point2 pmin = to_point(config.getfloatlist("mesh_min", std::nullopt, ",", 2));
        const Point2 pmax = to_point(config.getfloatlist("mesh_max", std::nullopt, ",", 2));
        min_x = pmin.first;
        min_y = pmin.second;
        max_x = pmax.first;
        max_y = pmax.second;
        if (max_x <= min_x || max_y <= min_y) throw ConfigError("bed_mesh: invalid min/max points");
    }
    orig_config_.x_count = mesh_config_.x_count = x_cnt;
    orig_config_.y_count = mesh_config_.y_count = y_cnt;
    orig_config_.mesh_min = mesh_min_ = Point2(min_x, min_y);
    orig_config_.mesh_max = mesh_max_ = Point2(max_x, max_y);

    const std::pair<int, int> pps = parse_config_pair(config, "mesh_pps", 2, 0, std::nullopt);
    orig_config_.mesh_x_pps = mesh_config_.mesh_x_pps = pps.first;
    orig_config_.mesh_y_pps = mesh_config_.mesh_y_pps = pps.second;
    orig_config_.algo = mesh_config_.algo = strip_lower(as_str(config.get("algorithm", Dflt(PyVal::str("lagrange")))));
    orig_config_.tension = mesh_config_.tension =
        as_real(config.getfloat("bicubic_tension", Dflt(PyVal::real(.2)), PyNum::real(0.), PyNum::real(2.)));
    verify_algorithm([](const std::string& msg) { throw ConfigError(msg); });
}

// K/extras/bed_mesh.py:439-478: Python raises what error(text) builds; here error throws, and the return after each call only ends a misbehaving error early
void BedMeshCalibrate::verify_algorithm(const std::function<void(const std::string&)>& error) {
    MeshParams& params = mesh_config_;
    const int x_pps = params.mesh_x_pps;
    const int y_pps = params.mesh_y_pps;
    if (params.algo != "lagrange" && params.algo != "bicubic") {
        error("bed_mesh: Unknown algorithm <" + params.algo + ">");
        return;
    }
    // Check the algorithm against the current configuration
    const int max_probe_cnt = std::max(params.x_count, params.y_count);
    const int min_probe_cnt = std::min(params.x_count, params.y_count);
    const std::string counts = std::to_string(params.x_count) + ", " + std::to_string(params.y_count);
    if (std::max(x_pps, y_pps) == 0) {
        // Interpolation disabled
        params.algo = "direct";
    } else if (params.algo == "lagrange" && max_probe_cnt > 6) {
        // Lagrange interpolation tends to oscillate when using more than 6 samples
        error("bed_mesh: cannot exceed a probe_count of 6 when using lagrange interpolation. Configured Probe Count: " + counts);
        return;
    } else if (params.algo == "bicubic" && min_probe_cnt < 4) {
        if (max_probe_cnt > 6) {
            error(
                "bed_mesh: invalid probe_count option when using bicubic interpolation.  Combination of 3 points on one axis with more than 6 on another is "
                "not permitted. Configured Probe Count: " +
                counts);
            return;
        }
        // bicubic interpolation with a probe_count of less than 4 points is logged and forces lagrange
        params.algo = "lagrange";
    }
}

// K/extras/bed_mesh.py:1294-1302
MoveSplitter::MoveSplitter(Config& config)
    : split_delta_z(as_real(config.getfloat("split_delta_z", Dflt(PyVal::real(.025)), PyNum::real(0.001)))),
      move_check_distance(as_real(config.getfloat("move_check_distance", Dflt(PyVal::real(5.)), PyNum::real(3.)))) {}

// K/extras/bed_mesh.py:1676-1713
ProfileManager::ProfileManager(Config& config, BedMesh& bedmesh) : name_(config.get_name()), printer_(config.get_printer()), bedmesh_(bedmesh) {
    const std::string& name = name_;
    // Fetch stored profiles from Config: the primary section is not a profile
    for (Config& profile : config.get_prefix_sections(name)) {
        if (profile.get_name() == name) continue;
        const std::string::size_type space = profile.get_name().find(' ');
        if (space == std::string::npos) throw std::out_of_range("list index out of range");   // Python: split(' ', 1)[1] of a name without a space
        const std::string pname = profile.get_name().substr(space + 1);
        const int64_t version = as_int(profile.getint("version", Dflt(PyVal::integer(0))));
        if (version != kVersion) {
            // the Python logs the incompatibility
            incompatible_profiles_.push_back(pname);
            continue;
        }
        Profile p;
        p.points = to_rows(profile.getlists("points", std::nullopt, {",", "\n"}, std::nullopt, ElemKind::Float));
        for (const ProfileOption& opt : kProfileOptions) {
            if (opt.kind == OptKind::Int) p.mesh_params.emplace_back(opt.key, profile.getint(opt.key));
            else if (opt.kind == OptKind::Real) p.mesh_params.emplace_back(opt.key, profile.getfloat(opt.key));
            else p.mesh_params.emplace_back(opt.key, profile.get(opt.key));
        }
        profiles_.emplace_back(pname, std::move(p));   // a repeated name cannot occur: section names are unique
    }
    // Register GCode
    printer_.gcode().register_command("BED_MESH_PROFILE", lbl::ProfileManagerCmdBEDMESHPROFILE, [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        cmd_BED_MESH_PROFILE(gcmd);
        return ph::gc::Step::done();
    }, false, std::string(kProfileHelp));
}

// K/extras/bed_mesh.py:93-142
BedMesh::BedMesh(Config& config) : printer_(config.get_printer()) {
    std::weak_ptr<bool> alive = alive_;
    printer_.register_event_handler("klippy:connect", lbl::BedMeshHandleConnect, [this, alive](const EventArgs&) {
        if (alive.lock()) handle_connect();
    });
    log_points_ = as_bool(config.getboolean("log_points", Dflt(PyVal::boolean(true))));
    // Truncate the number of points logged. Zero is no truncation.
    log_points_truncate_ = static_cast<int>(as_int(config.getint("log_points_truncate", Dflt(PyVal::integer(250)), PyNum::integer(0))));
    bmc_.emplace(config, *this);
    horizontal_move_z_ = as_real(config.getfloat("horizontal_move_z", Dflt(PyVal::real(5.))));
    fade_start_ = as_real(config.getfloat("fade_start", Dflt(PyVal::real(1.))));
    fade_end_ = as_real(config.getfloat("fade_end", Dflt(PyVal::real(0.))));
    fade_dist_ = fade_end_ - fade_start_;
    if (fade_dist_ <= 0.) fade_start_ = fade_end_ = kFadeDisable;
    const PyVal fade_target_v = config.getfloat("fade_target", Dflt(PyVal::none()));
    if (!is_none(fade_target_v)) base_fade_target_ = as_real(fade_target_v);
    GCodeDispatch& gcode = printer_.gcode();
    splitter_.emplace(config);
    // setup persistent storage
    pmgr_.emplace(config, *this);
    // register gcodes
    // :266-275
    gcode.register_command("BED_MESH_OUTPUT", lbl::BedMeshCmdBEDMESHOUTPUT, [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        const PrintFn respond_info = [&gcmd](const std::string& msg) { gcmd.respond_info(msg); };
        if (gcmd.get_int_or("PGP", 0)) {
            // Print Generated Points instead of mesh
            bmc_->print_generated_points(respond_info, true);
        } else if (!z_mesh_) {
            gcmd.respond_info("Bed has not been probed");
        } else {
            z_mesh_->print_probed_matrix(respond_info);
            z_mesh_->print_mesh([&gcmd](const std::string& msg) { gcmd.respond_raw(msg); }, horizontal_move_z_);
        }
        return ph::gc::Step::done();
    }, false, std::string(kOutputHelp));
    // :276-286: json.dumps of {mesh_min, mesh_max, z_positions}, the two tuples as lists
    gcode.register_command("BED_MESH_MAP", lbl::BedMeshCmdBEDMESHMAP, [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        if (z_mesh_) {
            const MeshParamList& params = z_mesh_->get_mesh_params();
            const char* site = "BedMesh.cmd_BED_MESH_MAP";
            StatusVal mesh_min = StatusVal::list();
            mesh_min.push(param_status(site, "min_x", mesh_param(params, "min_x")));
            mesh_min.push(param_status(site, "min_y", mesh_param(params, "min_y")));
            StatusVal mesh_max = StatusVal::list();
            mesh_max.push(param_status(site, "max_x", mesh_param(params, "max_x")));
            mesh_max.push(param_status(site, "max_y", mesh_param(params, "max_y")));
            StatusVal outdict = StatusVal::dict();
            outdict.set("mesh_min", std::move(mesh_min));
            outdict.set("mesh_max", std::move(mesh_max));
            outdict.set("z_positions", matrix_status(z_mesh_->get_probed_matrix()));
            gcmd.respond_raw("mesh_map_output " + py_json_dumps(outdict));
        } else {
            gcmd.respond_info("Bed has not been probed");
        }
        return ph::gc::Step::done();
    }, false, std::string(kMapHelp));
    // :287-289
    gcode.register_command("BED_MESH_CLEAR", lbl::BedMeshCmdBEDMESHCLEAR, [this](ph::gc::GCodeCommand&) -> ph::gc::Step {
        set_mesh(nullptr);
        return ph::gc::Step::done();
    }, false, std::string(kClearHelp));
    // :290-303
    gcode.register_command("BED_MESH_OFFSET", lbl::BedMeshCmdBEDMESHOFFSET, [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        if (z_mesh_) {
            std::array<std::optional<double>, 2> offsets{};
            const char* axes[] = {"X", "Y"};
            for (size_t i = 0; i < 2; i++) offsets[i] = get_float_opt(gcmd, axes[i]);
            z_mesh_->set_mesh_offsets(offsets);
            const std::optional<double> tool_offset = get_float_opt(gcmd, "ZFADE");
            if (tool_offset) tool_offset_ = *tool_offset;
            printer_.lookup_as<GCodeMove>("gcode_move")->reset_last_position();
        } else {
            gcmd.respond_info("No mesh loaded to offset");
        }
        return ph::gc::Step::done();
    }, false, std::string(kOffsetHelp));
    // Register dump webhooks
    std::shared_ptr<WebHooks> webhooks = printer_.lookup_as<WebHooks>("webhooks");
    webhooks->register_endpoint("bed_mesh/dump_mesh", motion_empty_endpoint());
    // Register transform
    std::shared_ptr<GCodeMove> gcode_move = printer_.load_as<GCodeMove>(config, "gcode_move", lbl::BedMeshInit);
    gcode_move->set_move_transform(this);
    // initialize status dict
    update_status();
}

// K/extras/bed_mesh.py:143-145
void BedMesh::handle_connect() { toolhead_ = printer_.lookup_object("toolhead"); }

// K/extras/bed_mesh.py:19-22
void bed_mesh_pause(Reactor& reactor) { reactor.pause(reactor.monotonic() + 0.006); }

void BedMesh::yield() {
    if (yield_hook_) yield_hook_();
    else bed_mesh_pause(printer_.reactor());
}

MoveTransform& BedMesh::toolhead_transform() {
    MoveTransform* toolhead = toolhead_ ? dynamic_cast<MoveTransform*>(toolhead_.get()) : nullptr;
    if (toolhead == nullptr) throw KcError("BedMesh.get_position: no toolhead position (klippy:connect has not run, or the toolhead is not a move transform)");
    return *toolhead;
}

// K/extras/bed_mesh.py:146-183
void BedMesh::set_mesh(std::shared_ptr<ZMesh> mesh) {
    if (mesh) mesh->set_yield([this] { yield(); });
    if (mesh && fade_end_ != kFadeDisable) {
        if (!base_fade_target_) {
            fade_target_ = mesh->get_z_average();
        } else {
            fade_target_ = *base_fade_target_;
            const std::pair<double, double> range = mesh->get_z_range();
            if (!(range.first <= fade_target_ && fade_target_ <= range.second) && fade_target_ != 0.) {
                // fade target is non-zero, out of mesh range
                const double err_target = fade_target_;
                z_mesh_ = nullptr;
                fade_target_ = 0.;
                throw CommandError("bed_mesh: ERROR, fade_target lies outside of mesh z range\nmin: " + fmt_real("%.4f", range.first) +
                                   ", max: " + fmt_real("%.4f", range.second) + ", fade_target: " + fmt_real("%.4f", err_target));
            }
        }
        const std::pair<double, double> range = mesh->get_z_range();
        if (fade_dist_ <= pynum::py_max(std::fabs(range.first), std::fabs(range.second))) {
            z_mesh_ = nullptr;
            fade_target_ = 0.;
            throw CommandError("bed_mesh:  Mesh extends outside of the fade range, please see the fade_start and fade_end options inexample-extras.cfg. "
                               "fade distance: " + fmt_real("%.2f", fade_dist_) + " mesh min: " + fmt_real("%.4f", range.first) +
                               "mesh max: " + fmt_real("%.4f", range.second));
        }
    } else {
        fade_target_ = 0.;
    }
    tool_offset_ = 0.;
    z_mesh_ = std::move(mesh);
    splitter_->initialize(z_mesh_.get(), fade_target_);
    // cache the current position before a transform takes place
    printer_.lookup_as<GCodeMove>("gcode_move")->reset_last_position();
    update_status();
}

// K/extras/bed_mesh.py:184-191
double BedMesh::get_z_factor(double z_pos) const {
    z_pos += tool_offset_;
    if (z_pos >= fade_end_) return 0.;
    if (z_pos >= fade_start_) return (fade_end_ - z_pos) / fade_dist_;
    return 1.;
}

// K/extras/bed_mesh.py:192-217: Return last, non-transformed position
std::vector<double> BedMesh::get_position() {
    MoveTransform& toolhead = toolhead_transform();
    if (!z_mesh_) {
        // No mesh calibrated, so send toolhead position
        last_position_ = toolhead.get_position();
        last_position_.at(2) -= fade_target_;
    } else {
        // return current position minus the current z-adjustment
        const std::vector<double> pos = toolhead.get_position();
        const double x = pos.at(0), y = pos.at(1), z = pos.at(2), e = pos.at(3);
        const double max_adj = z_mesh_->calc_z(x, y);
        double factor = 1.;
        const double z_adj = max_adj - fade_target_;
        const double fade_z_pos = z + tool_offset_;
        if (pynum::py_min(fade_z_pos, (fade_z_pos - max_adj)) >= fade_end_) {
            // Fade out is complete, no factor
            factor = 0.;
        } else if (pynum::py_max(fade_z_pos, (fade_z_pos - max_adj)) >= fade_start_) {
            // Likely in the process of fading out adjustment: the factor from the toolhead position
            factor = pynum::py_div(fade_end_ + fade_target_ - fade_z_pos, fade_dist_ - z_adj);
            factor = constrain(factor, 0., 1.);
        }
        const double final_z_adj = factor * z_adj + fade_target_;
        last_position_ = {x, y, z - final_z_adj, e};
    }
    return last_position_;
}

// K/extras/bed_mesh.py:218-238
void BedMesh::move(const std::vector<double>& newpos, double speed) {
    const double factor = get_z_factor(newpos.at(2));
    if (!z_mesh_ || factor == 0.) {
        // No mesh calibrated, or mesh leveling phased out.
        toolhead_transform().move({newpos.at(0), newpos.at(1), newpos.at(2) + fade_target_, newpos.at(3)}, speed);
    } else {
        splitter_->build_move(last_position_, newpos, factor);
        while (!splitter_->traverse_complete()) {
            const std::optional<std::vector<double>> split_move = splitter_->split();
            if (split_move && !split_move->empty()) toolhead_transform().move(*split_move, speed);
            else throw CommandError("Mesh Leveling: Error splitting move ");
        }
    }
    last_position_ = newpos;
}

namespace {

// a list of rows of Python reals
StatusVal matrix_status(const Matrix& m) {
    StatusVal rows = StatusVal::list();
    for (const std::vector<double>& row : m) {
        StatusVal r = StatusVal::list();
        for (double z : row) r.push(StatusVal::real(z));
        rows.push(std::move(r));
    }
    return rows;
}

// the tuple (x, y) of two Python reals
StatusVal point_status(const Point2& p) {
    StatusVal v = StatusVal::list();
    v.push(StatusVal::real(p.first));
    v.push(StatusVal::real(p.second));
    return v;
}

// one value of a mesh_params (a profile's or a mesh's): the int, real or text of its read (PROFILE_OPTIONS, :9-13; save_profile copies the mesh's own
// params, :1756-1758); site names the caller in the error
StatusVal param_status(const char* site, const std::string& key, const PyVal& v) {
    switch (v.kind) {
        case PyVal::Kind::Int: return StatusVal::integer(v.i);
        case PyVal::Kind::Float: return StatusVal::real(v.f);
        case PyVal::Kind::Str: return StatusVal::str(v.s);
        default: throw KcError(std::string(site) + ": mesh_params '" + key + "' is not an int, a real or a text");
    }
}

// :1715-1716 get_profiles() as a dict: {name: {'points': rows, 'mesh_params': {key: value}}} in profile order, each mesh_params in its own key order
StatusVal profiles_status(const std::vector<std::pair<std::string, ProfileManager::Profile>>& profiles) {
    StatusVal out = StatusVal::dict();
    for (const auto& [name, profile] : profiles) {
        StatusVal params = StatusVal::dict();
        for (const auto& [key, value] : profile.mesh_params) params.set(key, param_status("BedMesh.update_status", key, value));
        StatusVal entry = StatusVal::dict();
        entry.set("points", matrix_status(profile.points));
        entry.set("mesh_params", std::move(params));
        out.set(name, std::move(entry));
    }
    return out;
}

}  // namespace

// K/extras/bed_mesh.py:241-263: a snapshot; the profiles are those of the manager at this moment
void BedMesh::update_status() {
    BedMeshStatus new_status;
    new_status.profiles = profiles_status(pmgr_->get_profiles());
    if (z_mesh_) {
        const MeshParamList& params = z_mesh_->get_mesh_params();
        const Point2 mesh_min(as_real(mesh_param(params, "min_x")), as_real(mesh_param(params, "min_y")));
        const Point2 mesh_max(as_real(mesh_param(params, "max_x")), as_real(mesh_param(params, "max_y")));
        // get_probed_matrix() and get_mesh_matrix() yield
        Matrix probed_matrix = z_mesh_->get_probed_matrix();
        Matrix mesh_matrix = z_mesh_->get_mesh_matrix();
        new_status.profile_name = z_mesh_->get_profile_name();
        new_status.mesh_min = mesh_min;
        new_status.mesh_max = mesh_max;
        new_status.probed_matrix = std::move(probed_matrix);
        new_status.mesh_matrix = std::move(mesh_matrix);
    }
    status_ = std::move(new_status);
}

// K/extras/bed_mesh.py:239-240: self.status, in the key order of update_status
StatusVal BedMesh::get_status(double) {
    StatusVal st = StatusVal::dict();
    st.set("profile_name", StatusVal::str(status_.profile_name));
    st.set("mesh_min", point_status(status_.mesh_min));
    st.set("mesh_max", point_status(status_.mesh_max));
    st.set("probed_matrix", matrix_status(status_.probed_matrix));
    st.set("mesh_matrix", matrix_status(status_.mesh_matrix));
    st.set("profiles", status_.profiles);
    return st;
}

// K/extras/bed_mesh.py:1819-1820
ModulePtr bed_mesh_load_config(Printer&, Config& config) { return std::make_shared<BedMesh>(config); }

}  // namespace ph::kc
