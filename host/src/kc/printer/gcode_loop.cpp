// SPDX-License-Identifier: GPL-3.0-only
// The kc-owned dispatch loop of GCodeDispatch (contract 4.4, D1, D9, D20, D21; run): K/gcode.py:191-234, 244-251, 331-340. One source line is one counted
// line (the cost charge, the GLINE row and the S record of hooks.py _begin/_end), the errors are routed as gcode.py:211-224 routes them, and every top-level
// line answers ok after its error. See gcode_object.h.
#include <ph/kc/gcode_object.h>
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/printer.h>
#include <ph/kc/reactor.h>
#include <ph/kc/units/toolhead.h>
#include "ph/gcode_rt/step.h"
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ph::kc {

namespace {

// script.split('\n'): every element, a trailing empty one included ("" is one empty line)
std::vector<std::string> split_script(const std::string& script) {
    std::vector<std::string> out;
    size_t start = 0;
    for (;;) {
        const size_t nl = script.find('\n', start);
        if (nl == std::string::npos) { out.push_back(script.substr(start)); return out; }
        out.push_back(script.substr(start, nl - start));
        start = nl + 1;
    }
}

// (cmd.split() or [''])[0], upper-cased: the first whitespace-separated word, "" when there is none (hooks.py _begin)
std::string first_word(const std::string& cmd) {
    static const char kSpace[] = " \t\n\v\f\r\x1c\x1d\x1e\x1f";   // Python's str.isspace() over ASCII
    const std::string_view s = ph::gc::py_strip(cmd);
    return ph::gc::py_upper_ascii(s.substr(0, s.find_first_of(kSpace)));
}

}  // namespace

// K/gcode.py:191-225; contract 4.4. The handler and its extended flag are copied before the call (a handler that re-registers its own command would
// otherwise destroy the std::function that is running); an extended line that fails reparse_extended throws before begin_line, so it is not counted (D20).
void GCodeDispatch::process_commands(const std::vector<std::string>& lines, bool need_ack) {
    for (const std::string& raw : lines) {
        ph::gc::ParsedLine pl = ph::gc::parse_line(raw);
        const std::string cmd = pl.cmd;                               // the Python local `cmd` (a cmd_default hand-off renames gcmd, not it)
        ph::gc::GCodeCommand gcmd(std::move(pl.cmd), std::move(pl.origline), std::move(pl.params), need_ack,
                                  [this](const std::string& text) { runtime_->respond_raw(text); });
        const ph::gc::Entry* e = registry().find(gcmd.command());   // the active table: ready table, or base table before ready and after a shutdown
        Token tok;
        try {
            if (e) {
                ph::gc::Handler fn = e->fn;
                const bool extended = e->extended;
                if (extended) gcmd.reparse_extended();                // "Malformed command '<line>'" before the line is counted
                tok = begin_line(gcmd);
                ph::gc::Step st = fn(gcmd);                           // handlers are blocking (D21)
                if (st.kind != ph::gc::Step::Kind::Done) throw NotPortedError("GCodeDispatch.process_commands: Step::push", 4);
            } else {
                tok = begin_line(gcmd);
                ph::gc::Step st = ph::gc::Step::done();
                if (gcmd.command() == "M106" && is_printer_ready()) {
                    // gcode.py:301-304: M106 is ignored in file input, but `gcmd.get_float('S', 1.)` is evaluated first, so a malformed S is an error
                    // (Changes 88); the library's cmd_default lacks the is_fileinput clause and ph_gcode_rt is not edited (D1)
                    (void)gcmd.get_float_or("S", 1.0);
                } else {
                    st = runtime_->cmd_default(gcmd);                 // a numeric M117/M118/M23 line it hands to a registered handler stays this counted line
                }
                if (st.kind != ph::gc::Step::Kind::Done) throw NotPortedError("GCodeDispatch.process_commands: Step::push", 4);
            }
            end_line(tok);                                            // the S record: an explicit call, never a destructor
        } catch (const ph::gc::CommandError& err) {
            handle_command_error(tok, err.text(), need_ack);          // text(), not what()
        } catch (const CommandError& err) {
            handle_command_error(tok, err.what(), need_ack);          // D9: the same path (WebRequestError is a CommandError)
        } catch (const NotPortedError&) {
            throw;                                                    // D10, D21: a shell fails the run loudly with its site text; no row, no ack
        } catch (const std::exception&) {
            // Klipper's bare except (gcode.py:218-224). FiberKilled is not a std::exception: it passes with no S row, no ack and no event (F7 3.3)
            end_line(tok);
            const std::string msg = "Internal error on command:\"" + cmd + "\"";
            printer_.invoke_shutdown(msg);
            respond_error(msg);
            if (!need_ack) throw;
        }
        gcmd.ack();
    }
}

// gcode.py:211-215 in the order of the Python: the S record first (the wrapper's finally), then the echo, then the event; a nested frame raises again
void GCodeDispatch::handle_command_error(Token& tok, const std::string& text, bool need_ack) {
    end_line(tok);
    respond_error(text);
    printer_.send_event("gcode:command_error");
    if (!need_ack) throw CommandError(text);
}

// gcode.py:244-251: the library echoes (an info block first for a multi-line text, then "!! <first line>"); is_fileinput is always true in kc
void GCodeDispatch::respond_error(const std::string& msg) {
    runtime_->respond_error(msg);
    printer_.request_exit("error_exit");
}

// hooks.py _begin: the cost charge first (VTB 6), then the GLINE row, whose t is the clock after the charge
GCodeDispatch::Token GCodeDispatch::begin_line(const ph::gc::GCodeCommand& gcmd) {
    const StartArgs& args = printer_.start_args();
    if (args.cost_per_command_ms != 0 && args.charge_clock) args.charge_clock(args.cost_per_command_ms / 1000.0);
    Recorders& rec = printer_.recorders();
    const int64_t i = rec.gline++;
    if (rec.tape.enabled()) rec.tape.gline(i);                        // Changes 19: no behaviour change; independent of the writer stubs
    Token tok;
    tok.valid = true;
    tok.i = i;
    tok.cmd = first_word(gcmd.command());
    return tok;
}

// hooks.py _end: idempotent per token (a write_s_record that throws inside the try is not retried by a catch clause); nothing for an uncounted line
void GCodeDispatch::end_line(Token& tok) {
    if (!tok.valid) return;
    tok.valid = false;
    if (printer_.recorders().s.enabled()) printer_.write_s_record(tok.i, tok.cmd);   // Changes 19 (write_s_record returns at once when S is off, 4.3)
}

// K/gcode.py:226-227: no mutex, the caller is a handler
void GCodeDispatch::run_script_from_command(const std::string& script) { process_commands(split_script(script), false); }

// K/gcode.py:228-230: the same under the dispatcher mutex
void GCodeDispatch::run_script(const std::string& script) {
    Mutex::Guard guard(get_mutex());
    process_commands(split_script(script), false);
}

// K/gcode.py:331-340
void GCodeDispatch::request_restart(const std::string& result) {
    if (is_printer_ready()) {
        const std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
        const double print_time = toolhead->get_last_move_time();
        printer_.send_event("gcode:request_restart", EventArgs{{Value(print_time)}});
        toolhead->dwell(0.500);
        toolhead->wait_moves();
    }
    printer_.request_exit(result);
}

}  // namespace ph::kc
