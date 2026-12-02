// SPDX-License-Identifier: GPL-3.0-only
#include "ph/gcode_rt/runner.h"

#include "ph/gcode_rt/runtime.h"

#include <stdexcept>
#include <string>
#include <utility>

namespace ph::gc {

struct ScriptRunner::Frame {
    enum class State { Idle, Waiting, Child };
    std::vector<std::string> lines;
    size_t next = 0;
    bool need_ack = false;
    bool root = false;
    FrameOpts opts;
    JobDone done;
    State state = State::Idle;
    Wait wait;                         // while Waiting
    std::string cur_name;              // the command name as parsed, for 'Internal error on command:"<cmd>"'
    std::unique_ptr<GCodeCommand> cmd;  // the command in progress while Waiting or Child
};

namespace {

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

}  // namespace

ScriptRunner::ScriptRunner(GCodeRuntime& rt) : rt_(rt) { frames_.reserve(kMaxFrames); }
ScriptRunner::~ScriptRunner() = default;

void ScriptRunner::submit_console(const std::string& text, JobDone done) { submit(text, true, std::move(done)); }
void ScriptRunner::submit_script(const std::string& text, JobDone done) { submit(text, false, std::move(done)); }

void ScriptRunner::submit(const std::string& text, bool need_ack, JobDone done) {
    queue_.push_back(Job{text, need_ack, std::move(done)});
}

bool ScriptRunner::busy() const { return !frames_.empty() || !queue_.empty(); }
size_t ScriptRunner::depth() const { return frames_.size(); }

void ScriptRunner::abort_all(const std::string& reason) {
    // Take the state out first: a done callback may submit a new job, which must survive the abort.
    std::vector<std::unique_ptr<Frame>> frames = std::move(frames_);
    frames_.clear();
    frames_.reserve(kMaxFrames);
    std::deque<Job> queue = std::move(queue_);
    queue_.clear();
    std::vector<JobDone> dones;
    for (size_t i = frames.size(); i-- > 0;) {
        Frame& f = *frames[i];
        if (f.state == Frame::State::Waiting) rt_.host().cancel_wait(f.wait);
        if (f.opts.on_pop) f.opts.on_pop();
        if (f.root) {
            if (Observer* o = rt_.observer()) o->mutex(false);
            if (f.done) dones.push_back(std::move(f.done));
        }
    }
    for (Job& j : queue)
        if (j.done) dones.push_back(std::move(j.done));
    for (JobDone& d : dones) d(JobResult{false, reason});
}

void ScriptRunner::push_frame(std::unique_ptr<Frame> f) {
    // the caller has checked kMaxFrames; frames are heap objects, so the stack never recurses on the C stack
    frames_.push_back(std::move(f));
    if (frames_.size() > max_depth_) max_depth_ = frames_.size();
}

void ScriptRunner::start_next_job() {
    Job job = std::move(queue_.front());
    queue_.pop_front();
    if (Observer* o = rt_.observer()) o->mutex(true);
    auto f = std::make_unique<Frame>();
    f->lines = split_nl(job.text);
    f->need_ack = job.need_ack;
    f->root = true;
    f->done = std::move(job.done);
    push_frame(std::move(f));
}

// The command in progress is complete (its wait or child frame finished): gcmd.ack() of _process_commands
void ScriptRunner::finish_command(Frame& f) {
    if (f.cmd) f.cmd->ack();
    f.cmd.reset();
    f.state = Frame::State::Idle;
}

std::unique_ptr<ScriptRunner::Frame> ScriptRunner::take_top() {
    std::unique_ptr<Frame> fr = std::move(frames_.back());
    frames_.pop_back();
    if (fr->opts.on_pop) fr->opts.on_pop();
    return fr;
}

// Normal end of the top frame
void ScriptRunner::pop_frame() {
    std::unique_ptr<Frame> fr = take_top();
    if (fr->root) {
        if (Observer* o = rt_.observer()) o->mutex(false);
        if (fr->done) fr->done(JobResult{});
    } else if (!frames_.empty()) {
        finish_command(*frames_.back());
    }
}

void ScriptRunner::raise_at(bool internal, const std::string& msg) {
    for (;;) {
        Frame& f = *frames_.back();
        if (!internal) {
            rt_.respond_error(msg);
            if (Observer* o = rt_.observer()) o->send_event("gcode:command_error");
        } else {
            const std::string text = "Internal error on command:\"" + f.cur_name + "\"";
            rt_.shutdown(text);
            rt_.respond_error(text);
        }
        if (f.need_ack) {
            finish_command(f);  // gcmd.ack() after the except, then the next line
            return;
        }
        const bool catching = f.opts.catch_errors && !internal;
        std::unique_ptr<Frame> fr = take_top();
        if (fr->root) {
            if (Observer* o = rt_.observer()) o->mutex(false);
            if (fr->done) fr->done(JobResult{false, msg});
            return;
        }
        if (catching) {
            if (fr->opts.on_caught) fr->opts.on_caught(msg);
            finish_command(*frames_.back());
            return;
        }
        // raised at the parent's current line
    }
}

void ScriptRunner::dispatch_line(Frame& f, const std::string& line) {
    ParsedLine pl = parse_line(line);
    GCodeRuntime& rt = rt_;
    f.cur_name = pl.cmd;
    f.cmd = std::make_unique<GCodeCommand>(pl.cmd, pl.origline, std::move(pl.params), f.need_ack,
                                           [&rt](const std::string& s) { rt.respond_raw(s); });
    f.state = Frame::State::Idle;
    Step step;
    bool failed = false, internal = false;
    std::string err;
    try {
        if (const Entry* e = rt.registry().find(f.cmd->command())) {
            Handler fn = e->fn;  // the handler may re-register commands
            if (e->extended) f.cmd->reparse_extended();
            step = fn(*f.cmd);
        } else {
            step = rt.cmd_default(*f.cmd);
        }
        if (step.kind == Step::Kind::PushScript && frames_.size() >= kMaxFrames) {
            // the child frame is refused; its on_pop still runs once, so hooks the handler set up are undone
            if (step.opts.on_pop) step.opts.on_pop();
            throw CommandError("Macro nesting too deep (" + std::to_string(kMaxFrames) + ")");
        }
    } catch (const CommandError& e) {
        failed = true;
        err = e.text();
    } catch (const std::exception& e) {
        failed = internal = true;
        err = e.what();
    } catch (...) {
        failed = internal = true;
        err = "unknown exception";
    }
    if (failed) {
        raise_at(internal, err);
        return;
    }
    switch (step.kind) {
    case Step::Kind::Done:
        finish_command(f);
        break;
    case Step::Kind::Wait:
        f.wait = step.wait;
        f.state = Frame::State::Waiting;
        break;
    case Step::Kind::PushScript: {
        f.state = Frame::State::Child;
        auto child = std::make_unique<Frame>();
        child->lines = split_nl(step.script);
        child->need_ack = false;
        child->opts = std::move(step.opts);
        push_frame(std::move(child));
        break;
    }
    }
}

void ScriptRunner::tick(double now, int max_lines) {
    int budget = max_lines;
    for (;;) {
        if (frames_.empty()) {
            if (queue_.empty()) return;
            start_next_job();
            continue;
        }
        Frame& f = *frames_.back();
        if (f.state == Frame::State::Waiting) {
            std::string err;
            WaitState ws = rt_.host().wait_done(f.wait, now, &err);
            if (ws == WaitState::Pending) return;
            if (ws == WaitState::Failed) {
                raise_at(false, err);  // CommandError(err) at the line that began the wait
                continue;
            }
            finish_command(f);
            continue;
        }
        if (f.next >= f.lines.size()) {
            pop_frame();
            continue;
        }
        if (budget <= 0) return;
        --budget;
        dispatch_line(f, f.lines[f.next++]);
    }
}

}  // namespace ph::gc
