// SPDX-License-Identifier: GPL-3.0-only
// GCodeIo, the feed reader of the run phase (contract 4.4, D20; run): K/gcode.py:369-455 with is_fileinput always true. The reads are split on newlines, the
// unterminated tail waits in partial_input_, the EOF read asks for the restart tail and queues one empty line, a read nested inside a running line only queues,
// and the M112 pre-check is a plan 4 shell (D10). See gcode_object.h.
#include <ph/kc/gcode_object.h>
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/printer.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

namespace {

// Python's \s on a str pattern, for the ASCII range (str.isspace: \t \n \v \f \r, 0x1c-0x1f, space). Scenario text is ASCII (F7 H6): the non-ASCII
// whitespace of Unicode is not matched.
bool py_space(char c) {
    const unsigned char u = static_cast<unsigned char>(c);
    return u == ' ' || (u >= 0x09 && u <= 0x0d) || (u >= 0x1c && u <= 0x1f);
}

bool ascii_digit(char c) { return c >= '0' && c <= '9'; }

// m112_r.match(line) with m112_r = re.compile(r'^(?:[nN][0-9]+)?\s*[mM]112(?:\s|$)') (gcode.py:409), written by hand (no <regex>). Backtracking cannot find
// another match: without the optional group the line would have to start with \s* then [mM], but it starts with [nN]; fewer digits leave a digit next.
bool m112_match(const std::string& s) {
    size_t i = 0;
    if (s.size() >= 2 && (s[0] == 'n' || s[0] == 'N') && ascii_digit(s[1])) {
        i = 2;
        while (i < s.size() && ascii_digit(s[i])) ++i;
    }
    while (i < s.size() && py_space(s[i])) ++i;
    if (s.size() - i < 4 || (s[i] != 'm' && s[i] != 'M') || s.compare(i + 1, 3, "112") != 0) return false;
    i += 4;
    return i == s.size() || py_space(s[i]);   // `$` also matches before a final '\n', which a split line never holds
}

}  // namespace

// K/gcode.py:369-390 (the fields of a fileinput GCodeIO: no output handler, no fd until klippy:ready)
GCodeIo::GCodeIo(Printer& printer) : printer_(printer) {
    printer.register_event_handler("klippy:ready", lbl::GCodeIOHandleReady, [this](const EventArgs&) { handle_ready(); });
    printer.register_event_handler("klippy:shutdown", lbl::GCodeIOHandleShutdown, [this](const EventArgs&) { handle_shutdown(); });
}

void GCodeIo::register_feed() {
    fd_handle_ = printer_.reactor().register_fd(printer_.start_args().gcode_fd, [this](double t) { process_data(t); });
}

// K/gcode.py:391-395; a feed exists only when StartArgs::read_gcode is set
void GCodeIo::handle_ready() {
    ready_ = true;
    if (printer_.start_args().read_gcode && fd_handle_ == nullptr) register_feed();
}

// K/gcode.py:402-408 (_dump_debug writes only to the log, no recorded channel)
void GCodeIo::handle_shutdown() {
    if (!ready_) return;
    ready_ = false;
    printer_.request_exit("error_exit");
}

// K/gcode.py:410-455
void GCodeIo::process_data(double eventtime) {
    // data = str(os.read(self.fd, 4096).decode()): all the bytes that have arrived, up to 4096 (the buffer is on the heap, not on the fiber stack)
    std::string data(4096, '\0');
    const size_t n = printer_.start_args().read_gcode(eventtime, reinterpret_cast<uint8_t*>(&data[0]), data.size());
    data.resize(n);
    // lines = data.split('\n'); lines[0] = self.partial_input + lines[0]; self.partial_input = lines.pop()
    std::vector<std::string> lines;
    for (size_t start = 0;;) {
        const size_t nl = data.find('\n', start);
        if (nl == std::string::npos) { lines.push_back(data.substr(start)); break; }
        lines.push_back(data.substr(start, nl - start));
        start = nl + 1;
    }
    lines.front() = partial_input_ + lines.front();
    partial_input_ = std::move(lines.back());
    lines.pop_back();
    pending_commands_.insert(pending_commands_.end(), lines.begin(), lines.end());
    // Special handling for debug file input EOF
    if (n == 0) {
        if (!is_processing_data_) {
            if (fd_handle_) printer_.reactor().unregister_fd(fd_handle_);
            fd_handle_ = nullptr;
            printer_.gcode().request_restart("exit");
        }
        pending_commands_.push_back("");
    }
    // Handle case where multiple commands pending
    if (is_processing_data_ || pending_commands_.size() > 1) {
        if (pending_commands_.size() < 20) {
            for (const std::string& line : lines)        // Check for M112 out-of-order: self.gcode.cmd_M112(None), a shell until plan 4 (D10)
                if (m112_match(line)) throw NotPortedError("GCodeIO._process_data: M112 pre-check", 4);
        }
        if (is_processing_data_) {
            if (pending_commands_.size() >= 20) {        // Stop reading input
                if (fd_handle_) printer_.reactor().unregister_fd(fd_handle_);
                fd_handle_ = nullptr;
            }
            return;
        }
    }
    // Process commands: a read nested inside a running line appends to the fresh pending_commands_, which the next iteration takes
    is_processing_data_ = true;
    while (!pending_commands_.empty()) {
        std::vector<std::string> cur = std::move(pending_commands_);
        pending_commands_.clear();
        GCodeDispatch& gcode = printer_.gcode();
        Mutex::Guard g(gcode.get_mutex());
        gcode.process_commands(cur);
    }
    is_processing_data_ = false;
    if (fd_handle_ == nullptr) register_feed();
}

// GCodeIO.is_processing_data (the attribute)
bool GCodeIo::is_processing_data() const { return is_processing_data_; }

// len(GCodeIO.pending_commands)
size_t GCodeIo::pending_count() const { return pending_commands_.size(); }

}  // namespace ph::kc
