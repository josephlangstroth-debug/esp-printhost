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
    // Task 9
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

    GCodeRuntime& rt_;
    std::deque<Job> queue_;
    std::vector<std::unique_ptr<Frame>> frames_;
    size_t max_depth_ = 0;
};

}  // namespace ph::gc
