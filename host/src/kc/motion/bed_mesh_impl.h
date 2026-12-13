// SPDX-License-Identifier: GPL-3.0-only
// BedMesh and its helpers (contract 6.2, N.13): K/extras/bed_mesh.py:19-90, 93-303, 339-677, 846-990, 1215-1223, 1294-1302, 1676-1714 and K/extras/probe.py:376-405.
// The constructors of BedMesh, BedMeshCalibrate, ProbeManager, RapidScanHelper, MoveSplitter and ProfileManager, the point generation of the constructor (the
// rectangular and the round bed, the zero reference and the faulty regions), the klippy:connect handler, the transform registration at construction and
// get_position for a bed without a mesh run in the config phase and are real. The run phase is plan 3's (msh): ZMesh (zmesh.cpp, B.4-B.6), the splitter
// (splitter.cpp, B.7), the transform of BedMesh (set_mesh, get_z_factor, get_position and move with a mesh, update_status: B.8) and its status (update_status
// with the profiles, get_status: B.9), the commands OUTPUT, MAP, CLEAR and OFFSET (B.10) and the configuration path of BedMeshCalibrate (parse_gcmd_pair,
// parse_gcmd_coord, update_config, print_generated_points: B.11), BED_MESH_CALIBRATE with ProbeManager::start_probe (B.12) and the native ADAPTIVE
// (set_adaptive_mesh: B.16), ProfileManager's save, load, remove and BED_MESH_PROFILE (profile.cpp, B.17) and probe_finalize (B.18); the dump endpoint and the
// rapid scan (a plan 4 shell: D34) are still shells (D2).
// Private to host/src/kc/motion; tests reach it through this header, so every accessor a test names is public here.
#pragma once
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/gcode_move.h>
#include "ph/gcode_rt/command.h"
#include "probe_points_impl.h"

namespace ph::kc {

// K/extras/bed_mesh.py:17-18: raised by the point generation; BedMeshCalibrate turns it into a ConfigError in the constructor
struct BedMeshError : KcError { using KcError::KcError; };

// ---- the run phase (msh): ZMesh of K/extras/bed_mesh.py:1358-1673, in zmesh.cpp ----

using Matrix = std::vector<std::vector<double>>;                     // a list of rows (y index, then x index)
using MeshParamList = std::vector<std::pair<std::string, PyVal>>;    // Python's mesh_params dict in insertion order (ProfileManager::Profile::mesh_params)
using PrintFn = std::function<void(const std::string&)>;

// K/extras/bed_mesh.py:25-26, the module's own PEP 485 transcription (contract 4.15): abs(a-b) <= max(rel_tol * max(abs(a), abs(b)), abs_tol), with py_max
bool bed_mesh_isclose(double a, double b, double rel_tol = 1e-09, double abs_tol = 0.0);

// K/extras/bed_mesh.py:1358-1673. The reactor of Python is the yield function: _reactor_yield calls it when it is set (pause(reactor)), else does nothing.
// The matrix that build_mesh receives is copied; with the algorithm direct the mesh matrix is the same storage as the probed matrix (aliased()).
class ZMesh {
public:
    using Yield = std::function<void()>;
    // :1359-1397: a nullopt or empty name becomes "adaptive-%X" of this (Python's id(self)); a key missing from params is Python's KeyError (std::out_of_range)
    ZMesh(const MeshParamList& params, std::optional<std::string> name, Yield yield = {});
    void set_yield(Yield yield);
    // :1450-1454: the probed matrix, the sampling of the algorithm, print_mesh into a print that does nothing (Python's logging.debug), one yield
    void build_mesh(const Matrix& z_matrix);
    // :1401-1410: a copy rounded by py_round(z, 6), one yield per row; [[]] while the matrix is None (the mesh matrix of direct is the probed one)
    Matrix get_mesh_matrix();
    Matrix get_probed_matrix();
    const MeshParamList& get_mesh_params() const { return mesh_params_; }                                          // :1411-1412
    const std::string& get_profile_name() const { return profile_name_; }                                          // :1413-1414
    // :1415-1424: " %f" per value of the probed matrix; "bed_mesh: bed has not been probed" while it is None
    void print_probed_matrix(const PrintFn& print_func) const;
    // :1425-1449: get_mesh_matrix(), one yield, the header, one yield, then the rows from the last y index down ("  %f"), one yield each; the
    // matrix is never None, so the "Z Mesh not generated" branch is dead: an unbuilt mesh indexes [[]] at y mesh_y_count - 1 (std::out_of_range, IndexError)
    void print_mesh(const PrintFn& print_func, std::optional<double> move_z = std::nullopt);
    // :1455-1464: offset = calc_z once, then [probed, mesh] in turn (an aliased matrix loses it twice); a None matrix is the TypeError of len(None)
    void set_zero_reference(double xpos, double ypos);
    void set_mesh_offsets(const std::array<std::optional<double>, 2>& offsets);  // :1465-1468: a nullopt keeps the stored value
    double calc_z(double x, double y) const;                                // :1473-1483: 0. while no mesh is built
    std::pair<double, double> get_z_range() const;                          // :1484-1490: (0., 0.) while no mesh is built
    double get_z_average() const;                                           // :1491-1500: 0. while no mesh is built

    int mesh_x_count() const { return mesh_x_count_; }
    int mesh_y_count() const { return mesh_y_count_; }
    double mesh_x_dist() const { return mesh_x_dist_; }
    double mesh_y_dist() const { return mesh_y_dist_; }
    const Matrix& mesh_matrix() const;                                       // empty while Python's mesh_matrix is None
    const Matrix& probed_matrix() const;                                     // empty while Python's probed_matrix is None
    bool aliased() const { return aliased_; }                                // mesh_matrix is probed_matrix (algorithm direct)

private:
    enum class Algo { None, Lagrange, Bicubic, Direct };                     // None: an algo outside interpolation_algos (:1376-1381, .get gives None)
    struct CtlPts { double p0, p1, p2, p3, t; };

    void reactor_yield();                                                    // :1398-1400
    double get_x_coordinate(int index) const;                                // :1469-1470
    double get_y_coordinate(int index) const;                                // :1471-1472
    std::pair<double, int> get_linear_index(double coord, int axis) const;   // :1501-1518: (t, idx)
    void sample_direct(const Matrix& z_matrix);                              // :1519-1520
    void sample_lagrange(const Matrix& z_matrix);                            // :1521-1546
    std::pair<std::vector<double>, std::vector<double>> get_lagrange_coords() const;   // :1547-1554
    double calc_lagrange(const std::vector<double>& lpts, double c, int vec, int axis = 0) const;   // :1555-1573
    void sample_bicubic(const Matrix& z_matrix);                             // :1574-1602
    CtlPts get_x_ctl_pts(int x, int y) const;                                // :1603-1632
    CtlPts get_y_ctl_pts(int x, int y) const;                                // :1633-1662
    static double cardinal_spline(const CtlPts& p, double tension);          // :1663-1673
    Matrix spread_probed(const Matrix& z_matrix) const;                      // the list comprehension of :1524-1528 and :1579-1583

    Yield yield_;
    std::string profile_name_;
    std::optional<Matrix> probed_matrix_;
    std::optional<Matrix> mesh_matrix_;                                      // unused while aliased_
    bool aliased_ = false;
    MeshParamList mesh_params_;
    std::array<double, 2> mesh_offsets_{0., 0.};
    double mesh_x_min_;
    double mesh_x_max_;
    double mesh_y_min_;
    double mesh_y_max_;
    Algo algo_ = Algo::None;
    int mesh_x_count_;
    int mesh_y_count_;
    int x_mult_;
    int y_mult_;
    double mesh_x_dist_;
    double mesh_y_dist_;
};

// K/extras/bed_mesh.py:42-60: "<option>" holds one integer or a pair. Python hard-codes the section name bed_mesh in its texts.
// ConfigError "bed_mesh: malformed '<option>' value: <text>", "Option '<option>' in section bed_mesh must have a minimum of <n>" and "... a maximum of <n>".
std::pair<int, int> parse_config_pair(Config& config, const char* option, int def, std::optional<int> minval, std::optional<int> maxval);

// K/extras/bed_mesh.py:62-81: "<name>" holds one integer or a pair, each item int(v.strip()) of a split at ','. CommandError "Unable to parse parameter '<name>'"
// (the parameter absent, an item that is not an int, more than two items), "Parameter '<name>' must have a minimum of <n>" and "... a maximum of <n>".
std::pair<int, int> parse_gcmd_pair(const ph::gc::GCodeCommand& gcmd, const char* name, std::optional<int> minval = {}, std::optional<int> maxval = {});
// K/extras/bed_mesh.py:83-89: exactly two items py_float(v.strip()) of a split at ','; anything else is CommandError "Unable to parse parameter '<name>'"
Point2 parse_gcmd_coord(const ph::gc::GCodeCommand& gcmd, const char* name);

// K/extras/bed_mesh.py:342-418: Python's mesh_config dict (the entries x_count y_count mesh_x_pps mesh_y_pps algo tension) and orig_config (the same plus radius,
// origin, mesh_min, mesh_max)
struct MeshParams {
    int x_count = 0;
    int y_count = 0;
    int mesh_x_pps = 0;
    int mesh_y_pps = 0;
    std::string algo;
    double tension = 0.;
};
struct OrigParams : MeshParams {
    std::optional<double> radius;
    std::optional<Point2> origin;
    Point2 mesh_min{0., 0.};
    Point2 mesh_max{0., 0.};
};

// K/extras/bed_mesh.py:335-337
enum class ZrefMode { Disabled = 0, InMesh = 1, Probe = 2 };

// K/extras/bed_mesh.py:1214-1221: the two reads (speed above 0., horizontal_move_z); the scan itself is not ported in plan 3 (D34, Changes 56)
struct RapidScanHelper {
    explicit RapidScanHelper(Config& config);
    double speed;
    double scan_height;
    // :1223-1262: NotPortedError("RapidScanHelper.perform_rapid_scan", 4) (it needs atan, sin and cos, deferred by D34; no scenario reaches it)
    void perform_rapid_scan(const ph::gc::GCodeCommand& gcmd);
};

// K/extras/bed_mesh.py:846-1057: the probe points of the bed. The constructor reads scan_overshoot, zero_reference_position, builds the ProbePointsHelper
// (use_xy_offsets(True)) and the RapidScanHelper, then the faulty regions. iter_rapid_path and its generators are plan 3's.
class ProbeManager {
public:
    // the finalize_cb of :847 (BedMeshCalibrate.probe_finalize)
    using FinalizeFn = std::function<void(const std::vector<double>& offsets, const Matrix& positions)>;
    ProbeManager(Config& config, const OrigParams& orig_config);
    // Python passes finalize_cb to the constructor (:352-357); the plan 2 constructor takes none, so BedMeshCalibrate binds it right after constructing this
    void set_finalize(FinalizeFn fn) { finalize_ = std::move(fn); }
    // :903-913: METHOD lower-cased (default automatic); the `probe` object's get_status(0.) name starting probe_eddy_current with method rapid_scan is the
    // rapid scan (a plan 4 shell); otherwise an empty finalize_ is KcError "ProbeManager.start_probe: no finalize callback", else the helper's finalize
    // callback is bound to finalize_ (never a retry) at this call, not in the constructor, and probe_helper.start_probe(gcmd) runs
    void start_probe(const ph::gc::GCodeCommand& gcmd);
    // :924-987: the base points (serpentine), the zero reference mode (Disabled for probe_method "manual", a case-sensitive compare: :969), the overshoot,
    // the substitutes of the faulty regions, then probe_helper.update_probe_points(get_std_path(), 3). BedMeshError for the texts of the Python.
    void generate_points(const MeshParams& mesh_config, Point2 mesh_min, Point2 mesh_max, std::optional<double> radius, std::optional<Point2> origin,
                         const std::string& probe_method = "automatic");
    const std::vector<Point2>& get_base_points() const { return base_points_; }                   // :1043-1044
    std::vector<Point2> get_std_path() const;                                                     // :1046-1057: substitutes in place, the zero reference last in PROBE mode
    const std::optional<Point2>& get_zero_ref_pos() const { return zero_ref_pos_; }               // :915-916
    ZrefMode get_zero_ref_mode() const { return zref_mode_; }                                     // :918-919
    const std::map<int, std::vector<Point2>>& get_substitutes() const { return substitutes_; }    // :921-922: index -> points, ascending like Python's insertion order
    const std::vector<std::pair<Point2, Point2>>& faulty_regions() const { return faulty_regions_; }   // (c1, c3) of each region
    double cfg_overshoot() const { return cfg_overshoot_; }
    double overshoot() const { return overshoot_; }
    bool is_round() const { return is_round_; }
    const ProbePointsHelper& probe_helper() const { return probe_helper_; }
    const RapidScanHelper& rapid_scan_helper() const { return rapid_scan_helper_; }

private:
    void init_faulty_regions(Config& config);                                                     // :865-913
    void process_faulty_regions(Point2 min_pt, Point2 max_pt, std::optional<double> radius);      // :989-1041

    Printer& printer_;
    double cfg_overshoot_;
    const OrigParams& orig_config_;
    std::vector<std::pair<Point2, Point2>> faulty_regions_;
    double overshoot_;
    std::optional<Point2> zero_ref_pos_;
    ZrefMode zref_mode_ = ZrefMode::Disabled;
    std::vector<Point2> base_points_;
    std::map<int, std::vector<Point2>> substitutes_;
    bool is_round_;
    ProbePointsHelper probe_helper_;
    RapidScanHelper rapid_scan_helper_;
    FinalizeFn finalize_;                                                                         // B.12's start_probe reads it
};

class BedMesh;

// K/extras/bed_mesh.py:339-401, 402-478, 475-583, 585-652, 667-677: the mesh configuration, set_adaptive_mesh, update_config and the BED_MESH_CALIBRATE command
class BedMeshCalibrate {
public:
    // :339-363: bedmesh is the owning BedMesh (it passes *this); the probe manager's finalize is bound to probe_finalize right after its construction
    BedMeshCalibrate(Config& config, BedMesh& bedmesh);
    BedMeshCalibrate(const BedMeshCalibrate&) = delete;                      // the probe manager keeps a reference to orig_config_, its finalize holds `this`
    BedMeshCalibrate& operator=(const BedMeshCalibrate&) = delete;
    double adaptive_margin() const { return adaptive_margin_; }
    const MeshParams& mesh_config() const { return mesh_config_; }
    const OrigParams& orig_config() const { return orig_config_; }
    Point2 mesh_min() const { return mesh_min_; }
    Point2 mesh_max() const { return mesh_max_; }
    const std::optional<double>& radius() const { return radius_; }
    const std::optional<Point2>& origin() const { return origin_; }
    std::string profile_name() const { return profile_name_.value_or(std::string()); }   // "" while Python's _profile_name is None
    bool profile_name_is_none() const { return !profile_name_.has_value(); }
    const ProbeManager& probe_mgr() const { return *probe_mgr_; }
    ProbeManager& probe_mgr() { return *probe_mgr_; }
    // :372-401: the generated points through print (BED_MESH_OUTPUT PGP=1 passes force true): the offsets of the `probe` object (0. without one), the header
    // and one row per base point (truncated at log_points_truncate unless force; nothing without log_points unless force), the zero reference, the substitutes
    void print_generated_points(const PrintFn& print, bool force = false);
    // :475-583 (public for the tests): ADAPTIVE (int, default 0) 0 is false; no `exclude_object` object is gcmd.respond_info "Exclude objects not enabled.
    // Using full mesh..." and false; no objects is false without a text. Otherwise the bounds of every polygon point (Int or Float read as reals) widened by
    // ADAPTIVE_MARGIN (default adaptive_margin) and clamped to the original bounds, the six texts (Python's str of the tuples and lists, py_float_repr per
    // element), the probe counts (ceil of count * ratio, at least 3, or 4 when one axis exceeds 6 and the other is below 4), then the round bed (radius,
    // origin, bounds and an odd count, only when the adapted circle lies inside the configured one) or the rectangle (bounds and counts); the profile
    // name becomes None and the result true. An object without a polygon is std::out_of_range (Python's KeyError), no point at all a PyError (ValueError)
    bool set_adaptive_mesh(const ph::gc::GCodeCommand& gcmd);
    // :585-652: every call starts from orig_config; a parameter that is present or an ADAPTIVE that applies (:633) changes the configuration, verify_algorithm (CommandError), the points
    // (a BedMeshError propagates), "Generating new points..." and the table through gcmd.respond_info; without one only the points are generated again
    void update_config(const ph::gc::GCodeCommand& gcmd);
    // :678-825: the positions [py_round(x, 2), py_round(y, 2), z] (a yield before element i when i % 500 == 499), PROBE mode pops the reference and takes
    // its z as the z offset, the params (mesh_config, then min_x max_x min_y max_y of the base points, the first on ties), the substitutes averaged back,
    // the four ph::kc::CommandError texts of gcode.error, the rows (bed_mesh_isclose(y, prev y, 1e-09, .1) starts a row; a step that is not positive in x
    // inserts at index 0), the round-bed padding, ZMesh with the bedmesh yield (a BedMeshError of build_mesh becomes a CommandError), the IN_MESH zero
    // reference, set_mesh, the K text "Mesh Bed Leveling Complete" and save_profile unless the profile name is None. The logging.info lines and
    // _dump_points (logging only) are not kept.
    void probe_finalize(const std::vector<double>& offsets, const Matrix& positions);

private:
    void reactor_yield();                                                    // :364-366: pause(reactor), here bedmesh.yield()
    // :367-371: the pause of the generator before it hands out element i (i % interval == interval - 1)
    void reactor_yield_interval(size_t i, size_t interval = 100);
    void init_mesh_config(Config& config);                                   // :402-438
    // :439-478: error builds and throws the exception (the constructor's a ConfigError, update_config's a CommandError)
    void verify_algorithm(const std::function<void(const std::string&)>& error);

    Printer& printer_;
    BedMesh& bedmesh_;
    double adaptive_margin_;
    OrigParams orig_config_;
    std::optional<double> radius_;
    std::optional<Point2> origin_;
    Point2 mesh_min_{0., 0.};
    Point2 mesh_max_{0., 0.};
    MeshParams mesh_config_;
    std::optional<ProbeManager> probe_mgr_;
    std::optional<std::string> profile_name_ = std::string("default");      // nullopt is Python's None (set_adaptive_mesh, :583)
};

// K/extras/bed_mesh.py:1294-1355: the two reads of the constructor (bed_mesh.cpp, config phase); initialize, build_move and split (splitter.cpp, run phase).
// split() returns the next segment, the end of the move last (its z plus the offset of the end point), then nullopt (Python's None) once traverse_complete().
// The mesh is not owned (Python's z_mesh reference); build_move before initialize is Python's AttributeError on None, which BedMesh.move never reaches.
struct MoveSplitter {
    explicit MoveSplitter(Config& config);
    double split_delta_z;
    double move_check_distance;
    double fade_offset = 0.;                                                 // :1301; initialize sets it

    void initialize(ZMesh* mesh, double fade_offset);                       // :1303-1305
    // :1306-1316: the positions are copied; axis_move[i] = !bed_mesh_isclose(d, 0., 1e-09, 1e-10), total_move_length = py_sqrt(py_sum(the three squares))
    void build_move(const std::vector<double>& prev, const std::vector<double>& next, double factor);
    // :1331-1355; CommandError "bed_mesh: Slice distance is negative or greater than entire move length" from _set_next_move (:1321-1330)
    std::optional<std::vector<double>> split();
    bool traverse_complete() const { return traverse_complete_; }
    double total_move_length() const { return total_move_length_; }
    std::array<bool, 4> axis_move() const { return axis_move_; }
    const ZMesh* mesh() const { return z_mesh_; }

private:
    double calc_z_offset(const std::vector<double>& pos) const;              // :1317-1320
    void set_next_move(double distance_from_prev);                           // :1321-1330

    ZMesh* z_mesh_ = nullptr;
    std::vector<double> prev_pos_;
    std::vector<double> next_pos_;
    std::vector<double> current_pos_;
    double z_factor_ = 0.;
    double z_offset_ = 0.;
    bool traverse_complete_ = false;
    double distance_checked_ = 0.;
    double total_move_length_ = 0.;
    std::array<bool, 4> axis_move_{};
};

// K/extras/bed_mesh.py:9-12, 1676-1816: the stored profiles and the BED_MESH_PROFILE command
class ProfileManager {
public:
    struct Profile {
        std::vector<std::vector<double>> points;                             // the rows of the `points` list
        std::vector<std::pair<std::string, PyVal>> mesh_params;              // PROFILE_OPTIONS in that order (a saved one: the mesh's own order): an int, a real or a text each
    };
    // :1677-1713: bedmesh is the owning BedMesh (it passes *this), kept as bedmesh_
    ProfileManager(Config& config, BedMesh& bedmesh);
    const std::vector<std::pair<std::string, Profile>>& get_profiles() const { return profiles_; }               // :1715-1716
    const std::vector<std::string>& incompatible_profiles() const { return incompatible_profiles_; }
    // :1728-1766 (profile.cpp): no mesh is the K text "Unable to save ..."; else the rows "  " + ", ".join("%.6f") of get_probed_matrix(), one bedmesh yield per
    // row, configfile.set of version (Int 1), points ("\n" + the rows joined by "\n") and every mesh param in the mesh's own order (one yield per key), the
    // profile in a copy of the list (an existing name keeps its slot), update_status() and the 3-line K text
    void save_profile(const std::string& prof_name);
    // :1767-1779: an unknown name is CommandError "bed_mesh: Unknown profile [<name>]"; ZMesh(mesh_params, prof_name, the bedmesh yield) (Python passes the
    // reactor: build_mesh runs before set_mesh installs one), build_mesh (a BedMeshError becomes a CommandError of its text), then bedmesh.set_mesh
    void load_profile(const std::string& prof_name);
    // :1780-1794: configfile.remove_section("bed_mesh <name>"), the profile leaves a copy of the list, update_status() and the 3-line K text; an unknown name
    // is the K text "No profile named [<name>] to remove"
    void remove_profile(const std::string& prof_name);
    // :1796-1816: LOAD, SAVE, REMOVE in that order, the first present acts: a blank value is CommandError "Value for parameter '<key>' must be specified",
    // SAVE=default the reserved text (gcmd.respond_info); none is gcmd.respond_info "Invalid syntax '<commandline>'"
    void cmd_BED_MESH_PROFILE(const ph::gc::GCodeCommand& gcmd);

    static constexpr int kVersion = 1;                        // PROFILE_VERSION (:8)

private:
    std::string name_;                                        // config.get_name()
    Printer& printer_;
    BedMesh& bedmesh_;
    std::vector<std::pair<std::string, Profile>> profiles_;   // in the order of the sections (Python's dict keeps insertion order)
    std::vector<std::string> incompatible_profiles_;
};

// K/extras/bed_mesh.py:241-262 (update_status): the defaults are the dictionary of a printer without a mesh; with a mesh update_status fills the five fields;
// profiles is get_profiles() of the manager at that moment (Python replaces its profiles dict on every change, then calls update_status: :1759-1761, 1786-1787)
struct BedMeshStatus {
    std::string profile_name;
    Point2 mesh_min{0., 0.};
    Point2 mesh_max{0., 0.};
    std::vector<std::vector<double>> probed_matrix{std::vector<double>()};   // [[]]
    std::vector<std::vector<double>> mesh_matrix{std::vector<double>()};     // [[]]
    StatusVal profiles = StatusVal::dict();                                  // {name: {points: rows of Floats, mesh_params: {key: Int|Float|Str}}}
};

// K/extras/bed_mesh.py:19-22: pause(reactor) with DEFAULT_REACTOR_PAUSE_OFFSET 0.006: reactor.pause(reactor.monotonic() + 0.006)
void bed_mesh_pause(Reactor& reactor);

class BedMesh : public Module, public MoveTransform {
public:
    static constexpr const char* kLabel = "BedMesh";
    // :93-142 in order: the connect handler, log_points, log_points_truncate, BedMeshCalibrate, the fade reads, MoveSplitter, ProfileManager, OUTPUT MAP CLEAR OFFSET,
    // the dump endpoint, the gcode_move load, set_move_transform(this) (force false: ConfigError "G-Code move transform already specified"), the status
    explicit BedMesh(Config& config);
    BedMesh(const BedMesh&) = delete;                                        // the connect handler holds `this`, and gcode_move holds it as a transform
    BedMesh& operator=(const BedMesh&) = delete;
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }

    // :143-145: the klippy:connect handler. lookup_object('toolhead') (a ConfigError when there is none); the log of the generated points is not kept.
    void handle_connect();
    // :146-183: nullptr is None. A mesh gets the yield of this object; with the fade enabled the fade target (the mesh average or fade_target) and the two
    // CommandErrors, which leave no mesh and fade_target 0. but keep the splitter and the status; then tool_offset 0., the splitter, gcode_move's
    // reset_last_position and update_status
    void set_mesh(std::shared_ptr<ZMesh> mesh);
    double get_z_factor(double z_pos) const;                                 // :184-191
    std::vector<double> get_position() override;                             // :192-217: without a mesh z minus fade_target, with one minus the faded adjustment
    // :218-238: without a mesh or at factor 0 one toolhead move [x, y, z + fade_target, e], else the segments of the splitter from last_position; the
    // logging.info of the fade end is not kept
    void move(const std::vector<double>& newpos, double speed) override;
    void update_status();                                                    // :241-263
    // :239-240: the dictionary of the last update_status; keys profile_name, mesh_min, mesh_max, probed_matrix, mesh_matrix, profiles (contract 4.1, 4.2)
    StatusVal get_status(double eventtime) override;
    ZMesh* get_mesh() const { return z_mesh_.get(); }                        // :264-265
    void save_profile(const std::string& prof_name) { pmgr_->save_profile(prof_name); }   // :119 (self.save_profile = self.pmgr.save_profile)
    std::shared_ptr<ZMesh> z_mesh() const { return z_mesh_; }
    // Python's pause(self.reactor): the yield hook when one is set, else bed_mesh_pause(reactor) (ProfileManager and probe_finalize call it too)
    void yield();
    void set_yield_hook(std::function<void()> hook) { yield_hook_ = std::move(hook); }   // the test seam

    const std::vector<Point2>& base_points() const { return bmc_->probe_mgr().get_base_points(); }
    size_t std_path_len() const { return bmc_->probe_mgr().get_std_path().size(); }
    const BedMeshCalibrate& bmc() const { return *bmc_; }
    BedMeshCalibrate& bmc() { return *bmc_; }
    const MoveSplitter& splitter() const { return *splitter_; }
    const ProfileManager& pmgr() const { return *pmgr_; }
    const BedMeshStatus& status() const { return status_; }
    ModulePtr toolhead() const { return toolhead_; }                         // null until the connect handler has run
    bool log_points() const { return log_points_; }
    int log_points_truncate() const { return log_points_truncate_; }
    double horizontal_move_z() const { return horizontal_move_z_; }
    double fade_start() const { return fade_start_; }
    double fade_end() const { return fade_end_; }
    double fade_dist() const { return fade_dist_; }
    const std::optional<double>& base_fade_target() const { return base_fade_target_; }
    double fade_target() const { return fade_target_; }
    double tool_offset() const { return tool_offset_; }

private:
    static constexpr double kFadeDisable = 2147483647.;                      // 0x7FFFFFFF

    // self.toolhead as the move transform that get_position and move call; KcError while klippy:connect has not run or the toolhead is not one
    MoveTransform& toolhead_transform();

    Printer& printer_;
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);             // the connect handler outlives an object whose constructor threw
    std::vector<double> last_position_{0., 0., 0., 0.};
    bool log_points_ = true;
    int log_points_truncate_ = 250;
    std::optional<BedMeshCalibrate> bmc_;
    ModulePtr toolhead_;
    double horizontal_move_z_ = 5.;
    double fade_start_ = 1.;
    double fade_end_ = 0.;
    double fade_dist_ = 0.;
    std::optional<double> base_fade_target_;
    double fade_target_ = 0.;
    double tool_offset_ = 0.;
    std::optional<MoveSplitter> splitter_;
    std::optional<ProfileManager> pmgr_;
    BedMeshStatus status_;
    std::shared_ptr<ZMesh> z_mesh_;
    std::function<void()> yield_hook_;
};

// the table row's load_config (K/extras/bed_mesh.py:1819-1820)
ModulePtr bed_mesh_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
