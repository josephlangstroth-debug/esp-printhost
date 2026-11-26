// SPDX-License-Identifier: GPL-3.0-only
// The script runner: Klipper's blocking _process_commands / run_script as an explicit stack of frames that a
// tick drives, so a wait or a child script parks the stack instead of the C stack. Roots run one at a time in
// submission order (the FIFO of gcode.mutex).
#pragma once
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/host.h"
#include "ph/gcode_rt/step.h"

#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace ph::gc {

class GCodeRuntime;

class ScriptRunner {
public:
    explicit ScriptRunner(GCodeRuntime& rt);
    ~ScriptRunner();
    ScriptRunner(const ScriptRunner&) = delete;
    ScriptRunner& operator=(const ScriptRunner&) = delete;

    // _process_commands(need_ack=True) inside the mutex
    void submit_console(const std::string& text, JobDone done = {});
    // run_script (need_ack=False) inside the mutex
    void submit_script(const std::string& text, JobDone done = {});
    // Processes at most max_lines lines (a blank line counts), stops at a pending wait or when nothing is queued.
    void tick(double now, int max_lines = 60);
    bool busy() const;
    size_t depth() const;
    size_t max_depth_seen() const { return max_depth_; }
    // Pops every frame without an echo (on_pop runs, a pending wait is cancelled), drops the queue and calls every
    // unfinished done with ok=false and reason. Leaves the runner idle.
    void abort_all(const std::string& reason);

    static constexpr size_t kMaxFrames = 32;

private:
    struct Frame;
    struct Job {
        std::string text;
        bool need_ack;
        JobDone done;
    };
    void submit(const std::string& text, bool need_ack, JobDone done);
    void start_next_job();
    void dispatch_line(Frame& f, const std::string& line);
    void push_frame(std::unique_ptr<Frame> f);
    void pop_frame();
    void finish_command(Frame& f);
    // Pops the top frame and runs its on_pop (once)
    std::unique_ptr<Frame> take_top();
    // An error raised by the command at the current line of the top frame (gcode.py:191-230): echo at this level,
    // then ack and go on (need_ack frame), be caught (catch frame, CommandError only) or pop and raise the same
    // error at the parent's line. `internal` is the bare `except:` path (not a CommandError).
    void raise_at(bool internal, const std::string& msg);

    GCodeRuntime& rt_;
    std::deque<Job> queue_;
    std::vector<std::unique_ptr<Frame>> frames_;
    size_t max_depth_ = 0;
};

}  // namespace ph::gc
