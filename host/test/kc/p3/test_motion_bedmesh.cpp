// SPDX-License-Identifier: GPL-3.0-only
// Motion N.13 (contract 6.2; F2a 4.14; K/extras/bed_mesh.py:30-60, 93-142, 339-480, 846-990, 1215-1221, 1294-1302, 1676-1714, K/extras/probe.py:376-405): the
// bed_mesh unit and its helpers. Unit prefix motion_bedmesh_.
#include "../kctest.h"
#include "motion_testenv.h"
#include "../../../src/kc/motion/bed_mesh_impl.h"
#include "../../../src/kc/motion/gcode_move_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/units/gcode_move.h>
#include <ph/kc/units/toolhead.h>
#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace ph::kc;

namespace {

// the [bed_mesh] section of the owner chain's shape (F2a 4.14): the options the listing T#3203-3227 finds in the file
const std::string kBedMeshCfg =
    "[bed_mesh]\nprobe_count: 5,5\nmesh_min: 15,15\nmesh_max: 150,160\nmesh_pps: 2,2\nalgorithm: bicubic\nbicubic_tension: .2\nhorizontal_move_z: 5\nspeed: 200\n"
    "fade_start: 1.0\nfade_end: 10.0\nsplit_delta_z: 0.01\n";

// a move transform that stands at a fixed position
struct FakeTransform : MoveTransform {
  std::vector<double> get_position() override { return {1., 2., 3., 4.}; }
  void move(const std::vector<double>&, double) override {}
};

// the registered toolhead of a test: a ToolHead that is also a MoveTransform (the shape of the real class)
struct FakeToolHead : ToolHead, MoveTransform {
  explicit FakeToolHead(std::vector<double> pos) : pos_(std::move(pos)) {}
  const char* class_label() const override { return ToolHead::kLabel; }
  void flush_step_generation() override {}
  void note_step_generation_scan_time(double, double) override {}
  double get_last_move_time() override { return 0.; }
  void register_lookahead_callback(std::function<void(double)>) override {}
  void register_step_generator(std::function<void(double)>) override {}
  std::vector<double> get_position() override { return pos_; }
  void move(const std::vector<double>&, double) override {}
  std::vector<double> pos_;
};

ModulePtr load_unit(MotionFixture& f, const char* name) { return f.printer->load_object(f.root, name, Printer::OnMissing::Raise, lbl::PrinterReadConfig); }

std::shared_ptr<GCodeMoveImpl> load_gcode_move(MotionFixture& f) { return std::dynamic_pointer_cast<GCodeMoveImpl>(load_unit(f, "gcode_move")); }

// gcode_move is loaded first, as the owner chain has it by then (the load inside the constructor is a hit)
std::shared_ptr<BedMesh> load_bed_mesh(MotionFixture& f) {
  load_gcode_move(f);
  return std::dynamic_pointer_cast<BedMesh>(load_unit(f, "bed_mesh"));
}

bool has_entry(const std::vector<std::string>& list, const std::string& entry) { return std::find(list.begin(), list.end(), entry) != list.end(); }

// the text of the ConfigError that loading [bed_mesh] of `cfg` ends in, "" when it loads
std::string load_error(const std::string& cfg) {
  MotionFixture f(kMcu + cfg);
  return what_of([&] { load_bed_mesh(f); });
}

// the command, the label text of its owner, its description (the Python passes one for every command)
struct CmdRow { const char* cmd; const char* owner; const char* help; };

const CmdRow kBedMeshCommands[] = {   // F2a 4.14 T#3221, T#3229-3233 in registration order; the texts of bed_mesh.py:667, 1795, 266, 276, 287, 290 (help rule)
    {"BED_MESH_CALIBRATE", "BedMeshCalibrate.cmd_BED_MESH_CALIBRATE", "Perform Mesh Bed Leveling"},
    {"BED_MESH_PROFILE", "ProfileManager.cmd_BED_MESH_PROFILE", "Bed Mesh Persistent Storage management"},
    {"BED_MESH_OUTPUT", "BedMesh.cmd_BED_MESH_OUTPUT", "Retrieve interpolated grid of probed z-points"},
    {"BED_MESH_MAP", "BedMesh.cmd_BED_MESH_MAP", "Serialize mesh and output to terminal"},
    {"BED_MESH_CLEAR", "BedMesh.cmd_BED_MESH_CLEAR", "Clear the Mesh so no z-adjustment is made"},
    {"BED_MESH_OFFSET", "BedMesh.cmd_BED_MESH_OFFSET", "Add X/Y offsets to the mesh lookup"}};

// the help rule: every command of the table is registered with its description (the ready table is the one that holds them all)
void check_help(MotionFixture& f) {
  f.printer->gcode().registry().set_ready(true);
  for (const CmdRow& c : kBedMeshCommands) {
    const auto* entry = f.printer->gcode().registry().find(c.cmd);
    CHECK(entry != nullptr);
    if (entry) KC_CHECK_EQ(entry->help.value_or("<none>"), std::string(c.help));
  }
}

}  // namespace

KC_TEST(motion_bedmesh_read_order_values) {   // F2a 4.14 listing T#3203-3227: 24 getter calls, 16 tracked positions; speed twice and horizontal_move_z three times keep their first position
  MotionFixture f(kMcu + kBedMeshCfg);
  std::shared_ptr<BedMesh> bm = load_bed_mesh(f);
  CHECK(bm != nullptr);
  if (!bm) return;
  // scan_overshoot's default is the INT 0 (recorded int); mesh_radius, zero_reference_position, points, fade_target and faulty_region_1_min (default None) are
  // untracked; the last entry before the end is move_check_distance
  KC_CHECK_EQ(acc(f, "bed_mesh"),
              (std::vector<std::string>{"log_points=True", "log_points_truncate=250", "adaptive_margin=0.0", "probe_count=(5, 5)", "mesh_min=(15.0, 15.0)",
                                        "mesh_max=(150.0, 160.0)", "mesh_pps=(2, 2)", "algorithm='bicubic'", "bicubic_tension=0.2", "scan_overshoot=0",
                                        "horizontal_move_z=5.0", "speed=200.0", "fade_start=1.0", "fade_end=10.0", "split_delta_z=0.01",
                                        "move_check_distance=5.0"}));
  // the values the objects keep (the state dump of F2a 4.14)
  CHECK(bm->log_points());
  KC_CHECK_EQ(bm->log_points_truncate(), 250);
  KC_CHECK_BITS_EQ(bm->horizontal_move_z(), 5.);
  KC_CHECK_BITS_EQ(bm->fade_start(), 1.);
  KC_CHECK_BITS_EQ(bm->fade_end(), 10.);
  KC_CHECK_BITS_EQ(bm->fade_dist(), 9.);
  KC_CHECK_BITS_EQ(bm->fade_target(), 0.);
  KC_CHECK_BITS_EQ(bm->tool_offset(), 0.);
  CHECK(!bm->base_fade_target().has_value());
  KC_CHECK_BITS_EQ(bm->splitter().split_delta_z, 0.01);
  KC_CHECK_BITS_EQ(bm->splitter().move_check_distance, 5.);
  const BedMeshCalibrate& bmc = bm->bmc();
  KC_CHECK_BITS_EQ(bmc.adaptive_margin(), 0.);
  KC_CHECK_EQ(bmc.mesh_config().x_count, 5);
  KC_CHECK_EQ(bmc.mesh_config().y_count, 5);
  KC_CHECK_EQ(bmc.mesh_config().mesh_x_pps, 2);
  KC_CHECK_EQ(bmc.mesh_config().mesh_y_pps, 2);
  KC_CHECK_EQ(bmc.mesh_config().algo, std::string("bicubic"));
  KC_CHECK_BITS_EQ(bmc.mesh_config().tension, 0.2);
  CHECK(!bmc.orig_config().radius.has_value());
  CHECK(bmc.orig_config().mesh_min == Point2(15., 15.));
  CHECK(bmc.orig_config().mesh_max == Point2(150., 160.));
  KC_CHECK_EQ(bmc.profile_name(), std::string("default"));
  const ProbeManager& pm = bmc.probe_mgr();
  KC_CHECK_BITS_EQ(pm.cfg_overshoot(), 0.);
  KC_CHECK_BITS_EQ(pm.overshoot(), 0.);
  CHECK(!pm.get_zero_ref_pos().has_value());
  CHECK(pm.get_zero_ref_mode() == ZrefMode::Disabled);
  CHECK(!pm.is_round());
  CHECK(pm.faulty_regions().empty());
  KC_CHECK_BITS_EQ(pm.probe_helper().speed(), 200.);
  KC_CHECK_BITS_EQ(pm.probe_helper().default_horizontal_move_z(), 5.);
  KC_CHECK_BITS_EQ(pm.probe_helper().get_lift_speed(), 200.);
  CHECK(pm.probe_helper().use_offsets());
  KC_CHECK_BITS_EQ(pm.rapid_scan_helper().speed, 200.);
  KC_CHECK_BITS_EQ(pm.rapid_scan_helper().scan_height, 5.);
}

KC_TEST(motion_bedmesh_base_points) {   // F2a 4.14 state dump: x in 15, 48.75, 82.5, 116.25, 150 and y rows 15, 51.25, 87.5, 123.75, 160; math.floor(dist*100)/100 gives 33.75 and 36.25
  {
    MotionFixture f(kMcu + kBedMeshCfg);
    std::shared_ptr<BedMesh> bm = load_bed_mesh(f);
    CHECK(bm != nullptr);
    if (!bm) return;
    const std::vector<Point2>& pts = bm->base_points();
    KC_CHECK_EQ(pts.size(), (size_t)25);
    KC_CHECK_EQ(bm->std_path_len(), (size_t)25);
    if (pts.size() == 25) {
      const double xs[5] = {15.0, 48.75, 82.5, 116.25, 150.0};
      const double ys[5] = {15.0, 51.25, 87.5, 123.75, 160.0};
      for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 5; col++) {
          // row 0 runs left to right, row 1 right to left, and so on
          const double x = (row % 2 == 0) ? xs[col] : xs[4 - col];
          CHECK(pts[static_cast<size_t>(row * 5 + col)] == Point2(x, ys[row]));
        }
      }
      CHECK(pts[0] == Point2(15., 15.));
      CHECK(pts[1] == Point2(48.75, 15.));
      CHECK(pts[2] == Point2(82.5, 15.));
      CHECK(pts[3] == Point2(116.25, 15.));
      CHECK(pts[4] == Point2(150., 15.));
      CHECK(pts[5] == Point2(150., 51.25));
      CHECK(pts[24] == Point2(150., 160.));
    }
    CHECK(bm->bmc().probe_mgr().get_substitutes().empty());
    KC_CHECK_EQ(bm->bmc().probe_mgr().probe_helper().probe_points().size(), (size_t)25);   // update_probe_points(get_std_path(), 3)
  }
  // a faulty region over the point (48.75, 51.25) (index 8, on the reversed row): four substitutes, first and last swapped (bed_mesh.py:1018-1030)
  {
    MotionFixture f(kMcu + kBedMeshCfg + "faulty_region_1_min: 40, 40\nfaulty_region_1_max: 60, 60\n");
    std::shared_ptr<BedMesh> bm = load_bed_mesh(f);
    CHECK(bm != nullptr);
    if (!bm) return;
    CHECK(has_entry(acc(f, "bed_mesh"), "faulty_region_1_min=(40.0, 40.0)"));
    CHECK(has_entry(acc(f, "bed_mesh"), "faulty_region_1_max=(60.0, 60.0)"));
    const ProbeManager& pm = bm->bmc().probe_mgr();
    KC_CHECK_EQ(pm.faulty_regions().size(), (size_t)1);
    KC_CHECK_EQ(bm->base_points().size(), (size_t)25);
    KC_CHECK_EQ(pm.get_substitutes().size(), (size_t)1);
    auto sub = pm.get_substitutes().find(8);
    CHECK(sub != pm.get_substitutes().end());
    if (sub != pm.get_substitutes().end())
      CHECK(sub->second == (std::vector<Point2>{Point2(60., 51.25), Point2(48.75, 40.), Point2(48.75, 60.), Point2(40., 51.25)}));
    KC_CHECK_EQ(bm->std_path_len(), (size_t)28);
  }
  // the zero reference: outside the mesh the probe ends on it, inside it is only a mode
  {
    MotionFixture f(kMcu + kBedMeshCfg + "zero_reference_position: 0, 0\n");
    std::shared_ptr<BedMesh> bm = load_bed_mesh(f);
    CHECK(bm != nullptr);
    if (!bm) return;
    const ProbeManager& pm = bm->bmc().probe_mgr();
    CHECK(pm.get_zero_ref_mode() == ZrefMode::Probe);
    CHECK(pm.get_zero_ref_pos().has_value() && *pm.get_zero_ref_pos() == Point2(0., 0.));
    KC_CHECK_EQ(bm->std_path_len(), (size_t)26);
    CHECK(pm.get_std_path().back() == Point2(0., 0.));
  }
  {
    MotionFixture f(kMcu + kBedMeshCfg + "zero_reference_position: 50, 50\n");
    std::shared_ptr<BedMesh> bm = load_bed_mesh(f);
    CHECK(bm != nullptr);
    if (!bm) return;
    CHECK(bm->bmc().probe_mgr().get_zero_ref_mode() == ZrefMode::InMesh);
    KC_CHECK_EQ(bm->std_path_len(), (size_t)25);
  }
  // a round bed (bed_mesh.py:405-418, 944-973): radius 50 about (100, 100), five points per axis; only the points within the radius remain
  {
    MotionFixture f(kMcu + "[bed_mesh]\nmesh_radius: 50\nmesh_origin: 100, 100\n");
    std::shared_ptr<BedMesh> bm = load_bed_mesh(f);
    CHECK(bm != nullptr);
    if (!bm) return;
    const BedMeshCalibrate& bmc = bm->bmc();
    CHECK(bmc.radius().has_value() && *bmc.radius() == 50.);
    CHECK(bmc.origin().has_value() && *bmc.origin() == Point2(100., 100.));
    CHECK(bmc.mesh_min() == Point2(-50., -50.));
    CHECK(bmc.mesh_max() == Point2(50., 50.));
    CHECK(bmc.probe_mgr().is_round());
    const std::vector<Point2> want = {Point2(100., 50.), Point2(125., 75.), Point2(100., 75.), Point2(75., 75.), Point2(50., 100.), Point2(75., 100.),
                                      Point2(100., 100.), Point2(125., 100.), Point2(150., 100.), Point2(125., 125.), Point2(100., 125.), Point2(75., 125.),
                                      Point2(100., 150.)};
    CHECK(bm->base_points() == want);
    KC_CHECK_EQ(bm->std_path_len(), (size_t)13);
  }
}

KC_TEST(motion_bedmesh_constructor_rows) {   // F2a 4.14 items 1 to 6: the connect handler first, the commands in registration order, the endpoint, then gcode_move
  {
    MotionFixture f(kMcu + kBedMeshCfg);
    CHECK(load_gcode_move(f) != nullptr);
    const size_t n0 = f.rows().size();
    std::shared_ptr<BedMesh> bm = std::dynamic_pointer_cast<BedMesh>(load_unit(f, "bed_mesh"));
    CHECK(bm != nullptr);
    if (!bm) return;
    KC_CHECK_EQ(evs(delta(f, n0)),
                (std::vector<std::string>{"load_object|bed_mesh|Printer._read_config", "event_handler|klippy:connect|BedMesh.handle_connect",
                                          "gcode_cmd|BED_MESH_CALIBRATE|BedMeshCalibrate.cmd_BED_MESH_CALIBRATE",
                                          "gcode_cmd|BED_MESH_PROFILE|ProfileManager.cmd_BED_MESH_PROFILE", "gcode_cmd|BED_MESH_OUTPUT|BedMesh.cmd_BED_MESH_OUTPUT",
                                          "gcode_cmd|BED_MESH_MAP|BedMesh.cmd_BED_MESH_MAP", "gcode_cmd|BED_MESH_CLEAR|BedMesh.cmd_BED_MESH_CLEAR",
                                          "gcode_cmd|BED_MESH_OFFSET|BedMesh.cmd_BED_MESH_OFFSET", "load_hit|gcode_move|BedMesh.__init__"}));
    KC_CHECK_EQ(f.webhooks().endpoints, (std::vector<std::string>{"bed_mesh/dump_mesh"}));
    std::shared_ptr<GCodeMoveImpl> gm = f.printer->lookup_as<GCodeMoveImpl>("gcode_move");
    CHECK(gm != nullptr);
    if (gm) CHECK(gm->move_transform() == static_cast<MoveTransform*>(bm.get()));   // installed with force=false
    CHECK(bm->has_get_status());
    KC_CHECK_EQ(std::string(bm->class_label()), std::string("BedMesh"));
    check_help(f);
    // the status dictionary of a bed without a mesh (bed_mesh.py:241-249)
    CHECK(bm->status().profile_name.empty());
    CHECK(bm->status().mesh_min == Point2(0., 0.));
    CHECK(bm->status().mesh_max == Point2(0., 0.));
    CHECK(bm->status().probed_matrix == std::vector<std::vector<double>>(1));   // [[]]
    CHECK(bm->status().mesh_matrix == std::vector<std::vector<double>>(1));
    CHECK(bm->pmgr().get_profiles().empty());
    CHECK(bm->toolhead() == nullptr);
  }
  // without gcode_move loaded before, the load inside the constructor is a real one (a load_object row of its own, after the six commands and the endpoint)
  {
    MotionFixture f(kMcu + kBedMeshCfg);
    const size_t n0 = f.rows().size();
    CHECK(load_unit(f, "bed_mesh") != nullptr);
    const std::vector<std::string> rows = evs(delta(f, n0));
    KC_CHECK_EQ(rows.size(), (size_t)(8 + 24));   // load_object, handler, six commands, then the 24 rows of the gcode_move load (load row, seven handlers, sixteen commands)
    KC_CHECK_EQ(rows.at(8), std::string("load_object|gcode_move|BedMesh.__init__"));
  }
  // stored profiles (bed_mesh.py:1686-1707): the primary section is not one; a profile of another version is listed as incompatible and reads nothing else
  {
    MotionFixture f(kMcu + "[bed_mesh]\nmesh_min: 15,15\nmesh_max: 150,160\n[bed_mesh default]\nversion: 1\npoints:\n  0.1, 0.2\n  0.3, 0.4\nmin_x: 15\nmax_x: 150\n"
                          "min_y: 15\nmax_y: 160\nx_count: 2\ny_count: 2\nmesh_x_pps: 2\nmesh_y_pps: 2\nalgo: bicubic\ntension: 0.2\n[bed_mesh old]\nversion: 2\n");
    std::shared_ptr<BedMesh> bm = load_bed_mesh(f);
    CHECK(bm != nullptr);
    if (!bm) return;
    const auto& profiles = bm->pmgr().get_profiles();
    KC_CHECK_EQ(profiles.size(), (size_t)1);
    KC_CHECK_EQ(bm->pmgr().incompatible_profiles(), (std::vector<std::string>{"old"}));
    if (profiles.size() == 1) {
      KC_CHECK_EQ(profiles[0].first, std::string("default"));
      CHECK(profiles[0].second.points == (std::vector<std::vector<double>>{{0.1, 0.2}, {0.3, 0.4}}));
      std::vector<std::string> params;
      for (const auto& kv : profiles[0].second.mesh_params) params.push_back(kv.first + "=" + kv.second.repr());
      KC_CHECK_EQ(params, (std::vector<std::string>{"min_x=15.0", "max_x=150.0", "min_y=15.0", "max_y=160.0", "x_count=2", "y_count=2", "mesh_x_pps=2",
                                                    "mesh_y_pps=2", "algo='bicubic'", "tension=0.2"}));
    }
    KC_CHECK_EQ(acc(f, "bed_mesh default"),
                (std::vector<std::string>{"version=1", "points=((0.1, 0.2), (0.3, 0.4))", "min_x=15.0", "max_x=150.0", "min_y=15.0", "max_y=160.0", "x_count=2",
                                          "y_count=2", "mesh_x_pps=2", "mesh_y_pps=2", "algo='bicubic'", "tension=0.2"}));
    KC_CHECK_EQ(acc(f, "bed_mesh old"), (std::vector<std::string>{"version=2"}));
  }
}

KC_TEST(motion_bedmesh_transform_conflict_and_get_position) {   // K/extras/bed_mesh.py:139-140, 143-145, 192-199
  // a transform already installed: set_move_transform(self) has force=False
  {
    MotionFixture f(kMcu + kBedMeshCfg);
    std::shared_ptr<GCodeMoveImpl> gm = load_gcode_move(f);
    CHECK(gm != nullptr);
    if (!gm) return;
    FakeTransform other;
    CHECK(gm->set_move_transform(&other) == nullptr);
    KC_CHECK_EQ(what_of([&] { load_unit(f, "bed_mesh"); }), std::string("G-Code move transform already specified"));
    CHECK(f.printer->lookup_object("bed_mesh", nullptr) == nullptr);   // the failed load left nothing behind
    CHECK(gm->move_transform() == &other);
    // the connect handler the failed constructor registered must not reach the dead object
    f.identify();
    KC_CHECK_EQ(what_of([&] { f.connect(); }), std::string());
  }
  // no mesh: get_position is the toolhead position with z minus fade_target (0. here)
  MotionFixture f(kMcu + kBedMeshCfg);
  std::shared_ptr<BedMesh> bm = load_bed_mesh(f);
  CHECK(bm != nullptr);
  if (!bm) return;
  KC_CHECK_EQ(what_of([&] { bm->handle_connect(); }), std::string("Unknown config object 'toolhead'"));   // lookup_object('toolhead')
  KC_CHECK_EQ(what_of([&] { bm->get_position(); }),
              std::string("BedMesh.get_position: no toolhead position (klippy:connect has not run, or the toolhead is not a move transform)"));
  auto th = std::make_shared<FakeToolHead>(std::vector<double>{0., 0., 0., 0.});
  f.printer->add_object("toolhead", th, lbl::AddPrinterObjects);
  const size_t n0 = f.rows().size();
  KC_CHECK_EQ(what_of([&] { bm->handle_connect(); }), std::string());
  CHECK(bm->toolhead() == th);
  CHECK(evs(delta(f, n0)).empty());   // a lookup writes no row
  CHECK(bm->get_position() == (std::vector<double>{0., 0., 0., 0.}));
  th->pos_ = {5., 6., 7., 8.};
  CHECK(bm->get_position() == (std::vector<double>{5., 6., 7., 8.}));
  KC_CHECK_EQ(what_of([&] { bm->move({1., 2., 3., 4.}, 5.); }), std::string("BedMesh.move: plan 3"));
}

KC_TEST(motion_bedmesh_pair_parse) {   // K/extras/bed_mesh.py:42-60
  // the result, or the ConfigError text, of parse_config_pair over the option of a [bed_mesh] section holding `line`
  auto run = [](const std::string& line, int def, std::optional<int> minval, std::optional<int> maxval, std::pair<int, int>* out) {
    MotionFixture f(kMcu + "[bed_mesh]\n" + line);
    Config c = f.root.getsection("bed_mesh");
    return what_of([&] { *out = parse_config_pair(c, "probe_count", def, minval, maxval); });
  };
  std::pair<int, int> r{0, 0};
  KC_CHECK_EQ(run("probe_count: 5\n", 3, std::nullopt, std::nullopt, &r), std::string());
  CHECK(r == std::make_pair(5, 5));
  KC_CHECK_EQ(run("probe_count: 5, 4\n", 3, std::nullopt, std::nullopt, &r), std::string());
  CHECK(r == std::make_pair(5, 4));
  KC_CHECK_EQ(run("", 3, 3, std::nullopt, &r), std::string());   // absent: the default pair
  CHECK(r == std::make_pair(3, 3));
  KC_CHECK_EQ(run("probe_count: 1,2,3\n", 3, std::nullopt, std::nullopt, &r), std::string("bed_mesh: malformed 'probe_count' value: 1,2,3"));
  KC_CHECK_EQ(run("probe_count: 2,5\n", 3, 3, std::nullopt, &r), std::string("Option 'probe_count' in section bed_mesh must have a minimum of 3"));
  KC_CHECK_EQ(run("probe_count: 5,2\n", 3, 3, std::nullopt, &r), std::string("Option 'probe_count' in section bed_mesh must have a minimum of 3"));
  KC_CHECK_EQ(run("probe_count: 7\n", 3, 3, 6, &r), std::string("Option 'probe_count' in section bed_mesh must have a maximum of 6"));
  KC_CHECK_EQ(run("probe_count: 6\n", 3, 3, 6, &r), std::string());   // the bounds themselves pass
  CHECK(r == std::make_pair(6, 6));
}

KC_TEST(motion_bedmesh_error_texts) {   // K/extras/bed_mesh.py:421-478, 888-913, 944-948, 1006-1041: every text reaches the caller as a ConfigError
  const std::string mesh = "mesh_min: 15,15\nmesh_max: 150,160\n";
  KC_CHECK_EQ(load_error("[bed_mesh]\nmesh_min: 15,15\nmesh_max: 15,15\n"), std::string("bed_mesh: invalid min/max points"));
  KC_CHECK_EQ(load_error("[bed_mesh]\nmesh_min: 15,15\nmesh_max: 15.5,15.5\n"), std::string("bed_mesh: min/max points too close together"));
  KC_CHECK_EQ(load_error("[bed_mesh]\nalgorithm: foo\n" + mesh), std::string("bed_mesh: Unknown algorithm <foo>"));
  KC_CHECK_EQ(load_error("[bed_mesh]\nalgorithm: lagrange\nprobe_count: 7,7\n" + mesh),
              std::string("bed_mesh: cannot exceed a probe_count of 6 when using lagrange interpolation. Configured Probe Count: 7, 7"));
  KC_CHECK_EQ(load_error("[bed_mesh]\nalgorithm: bicubic\nprobe_count: 3,7\n" + mesh),
              std::string("bed_mesh: invalid probe_count option when using bicubic interpolation.  Combination of 3 points on one axis with more than 6 on "
                          "another is not permitted. Configured Probe Count: 3, 7"));
  KC_CHECK_EQ(load_error("[bed_mesh]\nprobe_count: 2,5\n" + mesh), std::string("Option 'probe_count' in section bed_mesh must have a minimum of 3"));
  KC_CHECK_EQ(load_error("[bed_mesh]\nmesh_radius: 50\nround_probe_count: 4\n"), std::string("bed_mesh: probe_count must be odd for round beds"));
  KC_CHECK_EQ(load_error("[bed_mesh]\nzero_reference_position: 0, 0\nfaulty_region_1_min: -5, -5\nfaulty_region_1_max: 5, 5\n" + mesh),
              std::string("bed_mesh: Cannot probe zero reference position at (0.00, 0.00) as it is located within a faulty region. Check the value for option "
                          "'zero_reference_position'"));
  KC_CHECK_EQ(load_error("[bed_mesh]\nfaulty_region_1_min: 40, 40\nfaulty_region_1_max: 60, 60\nfaulty_region_2_min: 50, 50\nfaulty_region_2_max: 70, 70\n" + mesh),
              std::string("bed_mesh: Existing faulty_region_1 [[40.0, 40.0], [60.0, 60.0]] overlaps added faulty_region_2 [[50.0, 50.0], [70.0, 70.0]]"));
  // a region that covers the whole mesh: no substitute of the first point lies inside it
  KC_CHECK_EQ(load_error("[bed_mesh]\nfaulty_region_1_min: 0, 0\nfaulty_region_1_max: 200, 200\n" + mesh),
              std::string("bed_mesh: Unable to generate coordinates for faulty region at index: 0"));
  // the options with a bound and no default of their own
  KC_CHECK_EQ(load_error("[bed_mesh]\n" + mesh + "bicubic_tension: 3\n"), std::string("Option 'bicubic_tension' in section 'bed_mesh' must have maximum of 2.0"));
  KC_CHECK_EQ(load_error("[bed_mesh]\n" + mesh + "split_delta_z: 0\n"), std::string("Option 'split_delta_z' in section 'bed_mesh' must have minimum of 0.001"));
  KC_CHECK_EQ(load_error("[bed_mesh]\n" + mesh), std::string());   // the section of the defaults loads
  // the failed load of the first case leaves no object behind
  MotionFixture f(kMcu + "[bed_mesh]\nmesh_min: 15,15\nmesh_max: 15,15\n");
  CHECK(!what_of([&] { load_bed_mesh(f); }).empty());
  CHECK(f.printer->lookup_object("bed_mesh", nullptr) == nullptr);
}
