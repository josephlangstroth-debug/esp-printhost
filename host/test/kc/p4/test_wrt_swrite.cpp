// SPDX-License-Identifier: GPL-3.0-only
// Printer::write_s_record (contract 4.3, 5.1): registry order, skips (no status, None), configfile and fastconfig hashed into cfg and never listed, pt and
// cpos from the toolhead, eventtime taken once per record, the tape muted while the providers run, no row when a provider throws.
#include "../kctest.h"
#include "p4_testenv.h"
#include "wrt_testenv.h"
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/chan_s.h>
#include <ph/kc/chan_t.h>
#include <ph/kc/errors.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/status.h>
#include <ph/kc/units/toolhead.h>
using namespace ph::kc;

namespace {
struct FakeObj : Module {
    FakeObj(const char* label, StatusVal b) : label_(label), body(std::move(b)) {}
    const char* class_label() const override { return label_; }
    bool has_get_status() const override { return true; }
    StatusVal get_status(double ev) override { seen = ev; ++calls; if (hook) hook(); return body; }
    const char* label_;
    StatusVal body;
    double seen = -1.0;
    int calls = 0;
    std::function<void()> hook;
};
struct NoStatus : Module { const char* class_label() const override { return "B"; } };
struct FakeHead : ToolHead {
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    StatusVal get_status(double) override { StatusVal d = StatusVal::dict(); d.set("homed_axes", StatusVal::str("xyz")); return d; }
    void flush_step_generation() override {}
    void note_step_generation_scan_time(double, double) override {}
    double get_last_move_time() override { return 0.0; }
    void register_lookahead_callback(std::function<void(double)>) override {}
    void register_step_generator(std::function<void(double)>) override {}
    double get_print_time() const override { return 0.25; }
    std::vector<double> get_commanded_pos() const override { return {50.0, 0.0, 0.0, 0.0}; }
};
// the gcode status is run's (a stub at HO-0): its entry is set to None so that the walk skips it
struct SFix { TestPrinter tp{""}; SFix() { tp.printer->registry().set("gcode", nullptr); tp.rec.s.enable(true); } };
}  // namespace

KC_TEST(p4wrt_s_write_registry_order_and_skips) { SFix f; f.tp.clock.advance(1.5); auto a = std::make_shared<FakeObj>("A", StatusVal::dict().set("x", StatusVal::integer(1)));
  auto c = std::make_shared<FakeObj>("C", StatusVal::dict().set("y", StatusVal::real(0.5))); auto& r = f.tp.printer->registry(); r.add("a", a); r.add("b", std::make_shared<NoStatus>()); r.add("c", c);
  f.tp.printer->write_s_record(2, "G1");
  KC_CHECK_EQ(f.tp.rec.s.lines(), (std::vector<std::string>{wr_S("{\"i\":2,\"cmd\":\"G1\",\"status\":{\"a\":{\"x\":1},\"c\":{\"y\":{\"f\":\"0x1.0000000000000p-1\"}}},\"pt\":null,\"cpos\":null,\"cfg\":\"95cb9b4f84ceff132cc7a875d8c192bf4997016a939ee64141c1fd628c0e8738\"}")}));
  KC_CHECK_EQ(a->seen, 1.5); KC_CHECK_EQ(c->seen, 1.5); KC_CHECK_EQ(a->calls, 1); }   // eventtime = reactor().monotonic(), once per record
KC_TEST(p4wrt_s_write_disabled_is_noop) { SFix f; f.tp.rec.s.enable(false); auto a = std::make_shared<FakeObj>("A", StatusVal::dict()); f.tp.printer->registry().add("a", a);
  f.tp.printer->write_s_record(0, "G1"); KC_CHECK_EQ(a->calls, 0); KC_CHECK_EQ(f.tp.rec.s.size(), size_t{0}); }
// lines() returns a copy, so a line is taken as a std::string value before KC_CHECK_EQ binds it (a reference into the temporary vector would dangle)
KC_TEST(p4wrt_s_write_toolhead_pt_cpos) { SFix f; f.tp.printer->registry().add("toolhead", std::make_shared<FakeHead>()); f.tp.printer->write_s_record(0, "G90");
  KC_CHECK_EQ(std::string(f.tp.rec.s.lines().at(0)), wr_S("{\"i\":0,\"cmd\":\"G90\",\"status\":{\"toolhead\":{\"homed_axes\":\"xyz\"}},\"pt\":{\"f\":\"0x1.0000000000000p-2\"},\"cpos\":[{\"f\":\"0x1.9000000000000p+5\"},{\"f\":\"0x0.0p+0\"},{\"f\":\"0x0.0p+0\"},{\"f\":\"0x0.0p+0\"}],\"cfg\":\"95cb9b4f84ceff132cc7a875d8c192bf4997016a939ee64141c1fd628c0e8738\"}")); }
KC_TEST(p4wrt_s_cfg_preimage) {   // configfile and fastconfig are hashed, never listed; the third hash is the one of fastconfig {"a":1}
  SFix f; StatusVal c = StatusVal::dict(); c.set("config", StatusVal::dict().set("sec", StatusVal::dict().set("opt", StatusVal::str("1")))).set("warnings", StatusVal::list()).set("save_config_pending", StatusVal::boolean(false)).set("save_config_pending_items", StatusVal::dict()).set("settings", StatusVal::dict());
  f.tp.printer->registry().add("configfile", std::make_shared<FakeObj>("PrinterConfig", c)); f.tp.printer->write_s_record(0, "G90");
  f.tp.printer->registry().add("fastconfig", std::make_shared<FakeObj>("Fast", StatusVal::dict().set("a", StatusVal::integer(1)))); f.tp.printer->write_s_record(1, "G90");
  const auto L = f.tp.rec.s.lines();   // [{"config":{"sec":{"opt":"1"}},"save_config_pending":false,"save_config_pending_items":{},"settings":{},"warnings":[]},null]  and the same with ,{"a":1} for the second
  KC_CHECK_EQ(L.at(0), wr_S("{\"i\":0,\"cmd\":\"G90\",\"status\":{},\"pt\":null,\"cpos\":null,\"cfg\":\"1a9101209e1c6f4c99a1b1de4ff382962af129b30fa6baecb285a485d6da922f\"}"));
  KC_CHECK_EQ(L.at(1), wr_S("{\"i\":1,\"cmd\":\"G90\",\"status\":{},\"pt\":null,\"cpos\":null,\"cfg\":\"99f79f9d030cc36cb8119b883d0fcd97f63de22fb527c356aa959870c4a39192\"}")); }
KC_TEST(p4wrt_s_write_tape_muted_and_provider_failure) { SFix f; double now = 0.0; f.tp.rec.tape.begin("t", "d", [&] { return now; }); auto a = std::make_shared<FakeObj>("A", StatusVal::dict()); f.tp.printer->registry().add("a", a);
  a->hook = [&] { f.tp.rec.tape.event("INSIDE"); }; f.tp.printer->write_s_record(0, "G1"); KC_CHECK_EQ(f.tp.rec.tape.size(), size_t{0}); KC_CHECK_EQ(f.tp.rec.s.size(), size_t{1});   // the providers run with the tape muted
  a->hook = [&] { throw NotPortedError("A.get_status", 4); }; bool threw = false; try { f.tp.printer->write_s_record(1, "G1"); } catch (const NotPortedError&) { threw = true; }
  KC_CHECK_EQ(threw, true); KC_CHECK_EQ(f.tp.rec.s.size(), size_t{1}); f.tp.rec.tape.event("AFTER"); KC_CHECK_EQ(f.tp.rec.tape.size(), size_t{1}); }   // no row for a failed record; the mute is released (a shell fails loudly, 4.4)
