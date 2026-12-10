// SPDX-License-Identifier: GPL-3.0-only
// parse_cli (contract 4.6, D17): the flag parser of kc_run. Exit 0 parsed, 2 usage with the one-line text in err; the --dict forms ("" for the main MCU);
// --list-labels decided before any other flag, as kc_run_main does.
#include "../kctest.h"
#include <ph/kc/run.h>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace ph::kc;

struct Res { int rc; CliArgs a; std::string err; };

Res cli(std::vector<std::string> v) {
    Res r{0, CliArgs(), std::string()};
    r.rc = parse_cli(v, r.a, r.err);
    return r;
}

// <name>=<file> per pair of a.dicts (kctest.h has no show overload for a vector of pairs)
std::vector<std::string> dk(const CliArgs& a) {
    std::vector<std::string> out;
    for (const auto& d : a.dicts) out.push_back(d.first + "=" + d.second);
    return out;
}
}  // namespace

KC_TEST(p4run_cli_defaults_and_modes) { auto r = cli({"--pi", "p", "--out", "o", "--scenario", "s.json"}); KC_CHECK_EQ(r.rc, 0); KC_CHECK_EQ(r.a.mode, std::string("config")); KC_CHECK_BITS_EQ(r.a.max_virtual_s, 600.0); CHECK(r.a.dicts.empty() && r.a.channels.empty() && !r.a.list_labels);
  auto q = cli({"--mode", "run", "--pi", "p", "--out", "o", "--scenario", "s.json", "--channels", "m,t", "--max-virtual-s", "30"}); KC_CHECK_EQ(q.rc, 0); KC_CHECK_EQ(q.a.mode, std::string("run")); KC_CHECK_EQ(q.a.channels, std::string("m,t")); KC_CHECK_BITS_EQ(q.a.max_virtual_s, 30.0); KC_CHECK_EQ(q.a.scenario, std::string("s.json")); }
KC_TEST(p4run_cli_usage_errors) {   // exit 2 and the one-line text, contract 4.6
  const std::vector<std::pair<std::vector<std::string>, std::string>> bad = {
    {{"--pi", "p", "--out", "o", "--bogus"}, "unknown flag --bogus"}, {{"--pi"}, "--pi needs a value"}, {{"--out", "o"}, "--pi is required"}, {{"--pi", "p"}, "--out is required"},
    {{"--mode", "fast", "--pi", "p", "--out", "o"}, "--mode must be config or run: fast"}, {{"--mode", "run", "--pi", "p", "--out", "o"}, "--mode run needs --scenario"},
    {{"--pi", "p", "--out", "o", "--channels", "m"}, "--channels is accepted in run mode only"},
    {{"--mode", "run", "--pi", "p", "--out", "o", "--scenario", "s", "--channels", "m,x"}, "--channels: unknown channel x"},
    {{"--pi", "p", "--out", "o", "--max-virtual-s", "abc"}, "--max-virtual-s: not a number: abc"}};
  for (const auto& b : bad) { auto r = cli(b.first); KC_CHECK_EQ(r.rc, 2); KC_CHECK_EQ(r.err, b.second); } }
KC_TEST(p4run_cli_dict_forms) {
  auto r = cli({"--pi", "p", "--out", "o", "--dict", "mcu=a.dict", "--dict", "rpi=b.dict"}); KC_CHECK_EQ(r.rc, 0); KC_CHECK_EQ(dk(r.a), (std::vector<std::string>{"=a.dict", "rpi=b.dict"}));
  auto s = cli({"--pi", "p", "--out", "o", "--dict", "a.dict"}); KC_CHECK_EQ(dk(s.a), (std::vector<std::string>{"=a.dict"}));
  auto t = cli({"--pi", "p", "--out", "o", "--dict", "/x=y/z.dict"}); KC_CHECK_EQ(dk(t.a), (std::vector<std::string>{"=/x=y/z.dict"}));   // an '=' after a '/' belongs to the path
  KC_CHECK_EQ(cli({"--pi", "p", "--out", "o", "--dict", "a", "--dict", "mcu=b"}).err, std::string("--dict given twice for the main MCU"));
  KC_CHECK_EQ(cli({"--pi", "p", "--out", "o", "--dict", "rpi=a", "--dict", "rpi=b"}).err, std::string("--dict given twice for MCU rpi")); }
KC_TEST(p4run_cli_list_labels_needs_nothing) { auto r = cli({"--list-labels"}); KC_CHECK_EQ(r.rc, 0); CHECK(r.a.list_labels); auto q = cli({"--bogus", "--list-labels"}); KC_CHECK_EQ(q.rc, 0); CHECK(q.a.list_labels); }   // decided before any other flag, as kc_run_main does today
KC_TEST(p4run_cli_channel_tokens_and_inputs) { auto r = cli({"--mode", "run", "--pi", "p", "--out", "o", "--scenario", "s", "--channels", "m,m2,k,s,e,t,cfg,obj", "--inputs", "in"}); KC_CHECK_EQ(r.rc, 0); KC_CHECK_EQ(r.a.inputs, std::string("in")); KC_CHECK_EQ(r.a.pi, std::string("p")); KC_CHECK_EQ(r.a.out, std::string("o")); }
