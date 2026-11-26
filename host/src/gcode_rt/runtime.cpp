// SPDX-License-Identifier: GPL-3.0-only
#include "ph/gcode_rt/runtime.h"

#include <utility>

namespace ph::gc {

namespace {

// Python's str.split('\n')
std::vector<std::string> split_nl(const std::string& s) {
    std::vector<std::string> out;
    size_t pos = 0;
    for (;;) {
        size_t nl = s.find('\n', pos);
        if (nl == std::string::npos) {
            out.push_back(s.substr(pos));
            return out;
        }
        out.push_back(s.substr(pos, nl - pos));
        pos = nl + 1;
    }
}

bool is_py_space(char c) { return c == ' ' || (c >= '\t' && c <= '\r') || (c >= 0x1c && c <= 0x1f); }

std::string strip(const std::string& s) { return std::string(py_strip(s)); }

}  // namespace

GCodeRuntime::GCodeRuntime(RuntimeHost& host, Observer* obs) : host_(host), obs_(obs), runner_(*this) {
    register_builtins();
}

void GCodeRuntime::register_builtins() {
    auto& reg = registry_;
    reg.register_command("M110", [](GCodeCommand&) { return Step::done(); }, true);  // Set Current Line Number
    reg.register_command("M112", [this](GCodeCommand&) {
        shutdown("Shutdown due to M112 command");
        return Step::done();
    }, true);
    reg.register_command("M115", [this](GCodeCommand& g) {
        const std::string msg = "FIRMWARE_NAME:Klipper FIRMWARE_VERSION:" + host_.software_version();
        if (!g.ack(msg)) g.respond_info(msg);
        return Step::done();
    }, true);
    reg.register_command("RESTART", [this](GCodeCommand&) {
        host_.request_restart("restart");
        return Step::done();
    }, true, "Reload config file and restart host software");
    reg.register_command("FIRMWARE_RESTART", [this](GCodeCommand&) {
        host_.request_restart("firmware_restart");
        return Step::done();
    }, true, "Restart firmware, host, and reload config");
    reg.register_command("ECHO", [](GCodeCommand& g) {
        g.respond_info(g.commandline());
        return Step::done();
    }, true);
    reg.register_command("STATUS", [this](GCodeCommand& g) {
        if (ready_) {
            g.respond_info("Klipper state: Ready");
            return Step::done();
        }
        std::string msg = host_.state_message(shutdown_, shutdown_msg_);
        size_t end = msg.size();
        while (end > 0 && is_py_space(msg[end - 1])) end--;
        msg.resize(end);
        throw CommandError(msg + "\nKlipper state: Not ready");
    }, true, "Report the printer status");
    reg.register_command("HELP", [this](GCodeCommand& g) {
        std::string out;
        if (!ready_) out += "Printer is not ready - not all commands available.\n";
        out += "Available extended commands:";
        for (const std::string& name : registry_.names()) {
            const Entry* e = registry_.find(name);
            if (!e || e->help.empty()) continue;
            std::string pad = name;
            if (pad.size() < 10) pad.append(10 - pad.size(), ' ');
            out += "\n" + pad + ": " + e->help;
        }
        g.respond_info(out);
        return Step::done();
    }, true, "Report the list of available extended G-Code commands");
}

void GCodeRuntime::connect() {
    for (auto& fn : connect_handlers_) fn();
}

void GCodeRuntime::set_ready() {
    ready_ = true;
    registry_.set_ready(true);
    respond_info("Klipper state: Ready", false);
    for (auto& fn : ready_handlers_) fn();
}

void GCodeRuntime::shutdown(const std::string& msg) {
    if (shutdown_) return;
    shutdown_ = true;
    shutdown_msg_ = msg;
    if (obs_) obs_->shutdown(msg);
    if (!ready_) return;
    ready_ = false;
    registry_.set_ready(false);
    respond_info("Klipper state: Shutdown", false);
}

void GCodeRuntime::respond_info(const std::string& msg, bool /*log*/) {
    std::string out = "// ";
    bool first = true;
    for (const std::string& line : split_nl(strip(msg))) {
        if (!first) out += "\n// ";
        first = false;
        out += strip(line);
    }
    respond_raw(out);
}

void GCodeRuntime::respond_error(const std::string& msg) {
    std::vector<std::string> lines = split_nl(strip(msg));
    if (lines.size() > 1) respond_info(msg, false);
    respond_raw("!! " + strip(lines[0]));
}

Step GCodeRuntime::cmd_default(GCodeCommand& gcmd) {
    const std::string cmd = gcmd.command();
    if (cmd == "M105") {
        // Don't warn about temperature requests when not ready
        gcmd.ack("T:0");
        return Step::done();
    }
    if (cmd == "M21") return Step::done();
    // C1: the not-ready error comes before the empty-command test
    if (!ready_) throw CommandError(host_.state_message(shutdown_, shutdown_msg_));
    if (cmd.empty()) return Step::done();
    if (cmd.find(' ') != std::string::npos) {
        // M117/M118/M23 with numeric or special characters after the name
        size_t end = cmd.find_first_of(" \t\n\v\f\r\x1c\x1d\x1e\x1f");
        std::string realcmd = cmd.substr(0, end);
        if (realcmd == "M117" || realcmd == "M118" || realcmd == "M23") {
            if (const Entry* e = registry_.find(realcmd)) {
                Handler fn = e->fn;
                bool extended = e->extended;
                gcmd.set_command(realcmd);
                if (extended) gcmd.reparse_extended();
                return fn(gcmd);
            }
        }
    } else if ((cmd == "M140" || cmd == "M104") && !gcmd.get_float_or("S", 0.0)) {
        return Step::done();
    } else if (cmd == "M107" || (cmd == "M106" && !gcmd.get_float_or("S", 1.0))) {
        return Step::done();
    }
    gcmd.respond_info("Unknown command:\"" + cmd + "\"");
    return Step::done();
}

}  // namespace ph::gc
