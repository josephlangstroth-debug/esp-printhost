// SPDX-License-Identifier: GPL-3.0-only
// parse_cli (contract 4.6; run; PC only): the flag parser of kc_run, without nlohmann so that kc_p4_tests links and tests it. A NotPortedError stub of T0.7;
// run writes it (kc_run_main.cpp keeps its own parser until then). See run.h.
#include <ph/kc/run.h>
#include <ph/kc/errors.h>
#include <string>
#include <vector>

namespace ph::kc {

int parse_cli(const std::vector<std::string>&, CliArgs&, std::string&) { throw NotPortedError("parse_cli", 3); }

}  // namespace ph::kc
