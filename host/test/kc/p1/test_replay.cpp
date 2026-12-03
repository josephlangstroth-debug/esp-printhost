// SPDX-License-Identifier: GPL-3.0-only
// Task P1.16: the tape replay driver (contract sections 3.6, 4.1 and 4.8), unit prefix replay_.
// Tapes are built here as text with hexfloat(); the header's dict_sha256 is "x" (a test with a hash check says so).
#include "../kctest.h"
#include "../kctest_json.h"
#include "../golden/skr2_dict.h"
#include <ph/kc/chan_m.h>
#include <ph/kc/chelper.h>
#include <ph/kc/cmdenc.h>
#include <ph/kc/dictionary.h>
#include <ph/kc/digest.h>
#include <ph/kc/mcu_msg.h>
#include <ph/kc/replay.h>
#include <ph/kc/sha256.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

extern "C" {
#include <kc_shim.h>
}

using namespace ph::kc;

namespace {

// ---------------------------------------------------------------- tape text

std::string D(double v) { return "\"" + hexfloat(v) + "\""; }

std::string join(std::initializer_list<std::string> parts) {
    std::string s;
    for (const std::string& p : parts) s += (s.empty() ? "" : ",") + p;
    return s;
}

struct Tape {
    std::string text;
    int n = 0;
    explicit Tape(const std::string& dict_sha = "x", const std::string& scenario = "inline") {
        text = "{\"tape\":1,\"klipper\":\"2817b348e23c779b68ae5f27f2b9b9af8cfcf0da\",\"scenario\":\"" + scenario + "\",\"python\":\"3.12.3\",\"dict_sha256\":\"" +
               dict_sha + "\"}\n";
    }
    Tape& fn(const std::string& name, const std::string& args, const std::string& r = std::string()) {
        text += "{\"n\":" + std::to_string(n++) + ",\"t\":\"0x0.0p+0\",\"fn\":\"" + name + "\",\"a\":[" + args + "]" +
                (r.empty() ? "" : ",\"r\":\"" + r + "\"") + "}\n";
        return *this;
    }
    Tape& ev(const std::string& name, const std::string& extra = std::string()) {
        text += "{\"n\":" + std::to_string(n++) + ",\"t\":\"0x0.0p+0\",\"ev\":\"" + name + "\"" + (extra.empty() ? "" : "," + extra) + "}\n";
        return *this;
    }
    Tape& raw(const std::string& line) {
        text += line + "\n";
        n++;
        return *this;
    }
};

const std::string kSq0 = "\"serialqueue:0\"", kSc0 = "\"stepcompress:0\"", kSk0 = "\"stepper_kinematics:0\"", kTq0 = "\"trapq:0\"", kSs0 = "\"steppersync:0\"";

// the rows of the inline scene up to steppersync_set_time (the brief's list); `with_sq` false leaves out the serialqueue_alloc row
void add_inline_setup(Tape& t, bool with_sq = true) {
    if (with_sq) t.fn("serialqueue_alloc", "7,102,0", "serialqueue:0");
    t.fn("stepcompress_alloc", "7", "stepcompress:0");
    t.fn("stepcompress_fill", join({kSc0, "4200", "22", "21"}));
    t.fn("stepcompress_set_invert_sdir", join({kSc0, "0"}));
    t.fn("cartesian_stepper_alloc", "120", "stepper_kinematics:0");
    t.fn("trapq_alloc", "", "trapq:0");
    t.fn("itersolve_set_trapq", join({kSk0, kTq0}));
    t.fn("itersolve_set_stepcompress", join({kSk0, kSc0, D(0.0125)}));
    t.fn("steppersync_alloc", join({kSq0, "[" + kSc0 + "]", "1", "64"}), "steppersync:0");
    t.fn("steppersync_set_time", join({kSs0, D(0.0), D(168e6)}));
}

// 3 mm at 0.0125 mm per step = 240 steps; the flush clock is that of 2.0 s (steps are made only between the last flush time and the new one)
void add_inline_move(Tape& t) {
    t.fn("trapq_append", join({kTq0, D(1.0), D(0.1), D(0.2), D(0.1), D(0), D(0), D(0), D(1), D(0), D(0), D(0), D(10), D(100)}));
    t.fn("itersolve_generate_steps", join({kSk0, D(2.0)}));
    t.fn("steppersync_flush", join({kSs0, "336000000", "0"}));
}

Tape inline_tape() {
    Tape t;
    add_inline_setup(t);
    t.ev("READY");
    add_inline_move(t);
    return t;
}

// ---------------------------------------------------------------- running

struct Run {
    ReplayResult res{false, -1, std::string(), 0, 0};
    std::vector<std::pair<int64_t, Digest>> cases;
};

// errorf text of the vendored code is collected, not printed
struct ErrorfCatcher {
    std::vector<std::string> lines;
    ErrorfCatcher() { chelper::set_error_hook([this](const std::string& s) { lines.push_back(s); }); }
    ~ErrorfCatcher() { chelper::set_error_hook(nullptr); }
};

Run run(RecordingSink& sink, const std::string& text, ReplayOptions opt = ReplayOptions()) {
    Run r;
    std::istringstream in(text);
    Digest dg;
    opt.on_case_done = [&](int64_t id, const Digest& d) { r.cases.emplace_back(id, d); };
    r.res = replay_tape(in, sink, &dg, opt);
    return r;
}

// what two runs must agree on, one string per record
std::vector<std::string> shape(const RecordingSink& s) {
    std::vector<std::string> out;
    for (const RecordingSink::Rec& r : s.records()) {
        const McuMsg& m = r.msg;
        out.push_back(std::string(m.bytes.begin(), m.bytes.end()) + "|cq" + std::to_string(m.cq) + "|" + std::to_string(m.min_clock) + "|" +
                      std::to_string(m.req_clock) + "|" + (m.from_python ? "py" : "batch") + "|" + std::string(1, r.phase) + "|case" +
                      std::to_string(r.case_id));
    }
    return out;
}

// a payload as its VLQ integers, the first being the message id (msgblock.c parse_int)
std::vector<int64_t> vlqs(const std::vector<uint8_t>& b) {
    std::vector<int64_t> out;
    size_t i = 0;
    while (i < b.size()) {
        uint8_t c = b[i++];
        uint32_t v = c & 0x7f;
        if ((c & 0x60) == 0x60) v |= static_cast<uint32_t>(-0x20);
        while ((c & 0x80) && i < b.size()) {
            c = b[i++];
            v = (v << 7) | (c & 0x7f);
        }
        out.push_back(static_cast<int32_t>(v));
    }
    return out;
}

struct StepSums {
    int64_t queue_step_count = 0, queue_steps = 0, set_dir = 0;
};
StepSums sums(const RecordingSink& s) {
    StepSums r;
    for (const RecordingSink::Rec& rec : s.records()) {
        std::vector<int64_t> v = vlqs(rec.msg.bytes);
        if (v.empty()) continue;
        if (v[0] == 22 && v.size() >= 5) { r.queue_steps++; r.queue_step_count += v[3]; }
        if (v[0] == 21) r.set_dir++;
    }
    return r;
}

size_t count_py(const RecordingSink& s, bool py) {
    size_t n = 0;
    for (const RecordingSink::Rec& r : s.records()) n += r.msg.from_python == py;
    return n;
}

const Dictionary& skr2() {
    static Dictionary d;
    static bool ok = [] { std::string e; return d.load_json(testdata::kSkr2DictJson, &e); }();
    if (!ok) { g_fail++; printf("FAIL %s:%d  the SKR2 dictionary does not load\n", __FILE__, __LINE__); }
    return d;
}

const char* const kEmptySha = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";

// the inline scene driven through the facade directly (what the replay must reproduce)
void direct_inline(RecordingSink& sink) {
    using namespace ph::kc::chelper;
    SinkQueue q(sink);
    Trapq tq;
    StepCompress sc(7);
    sc.fill(4200, 22, 21);
    sc.set_invert_sdir(0);
    StepperKinematics sk = StepperKinematics::cartesian('x');
    sk.set_trapq(&tq);
    sk.set_stepcompress(&sc, 0.0125);
    StepperSync ss(q.raw(), {&sc}, 64);
    ss.set_time(0.0, 168e6);
    sink.mark_ready();
    tq.append(1.0, 0.1, 0.2, 0.1, 0, 0, 0, 1, 0, 0, 0, 10, 100);
    sk.generate_steps(2.0);
    ss.flush(336000000, 0);
}

}  // namespace

KC_TEST(replay_inline_matches_direct_facade) {
    Tape t = inline_tape();
    if (std::getenv("KCT_WRITE_TAPES")) {   // the CLI check of task P1.16 reads this tape; kc_replay compares the header's hash with the compiled-in dictionary
        Tape file_tape(testdata::kSkr2DictSha256Hex);
        add_inline_setup(file_tape);
        file_tape.ev("READY");
        add_inline_move(file_tape);
        std::error_code ec;
        std::filesystem::create_directories(kct::tape_dir(), ec);
        std::ofstream f(kct::tape_dir() + "/t16-inline.tape.jsonl", std::ios::binary);
        f << file_tape.text;
    }
    kc_shim_reset_ids();
    RecordingSink a;
    Run ra = run(a, t.text);
    KC_CHECK_EQ(ra.res.ok, true);
    KC_CHECK_EQ(ra.res.exit_code, 0);
    KC_CHECK_EQ(ra.res.error, "");
    KC_CHECK_EQ(ra.res.errorf_count, 0u);
    KC_CHECK_EQ(ra.res.rows, 14u);
    KC_CHECK_EQ(ra.cases.size(), 1u);   // a tape without CASE rows is case 0

    kc_shim_reset_ids();
    RecordingSink b;
    direct_inline(b);

    KC_CHECK_EQ(a.records().size() > 0, true);
    KC_CHECK_EQ(a.records().size(), b.records().size());
    KC_CHECK_EQ(shape(a) == shape(b), true);   // bytes, cq, min/req clock, from_python, phase (and case -1) equal
    StepSums sa = sums(a);
    KC_CHECK_EQ(sa.queue_step_count, 240);
    KC_CHECK_EQ(sa.set_dir, 1);
    KC_CHECK_EQ(count_py(a, true), 0u);
    for (const RecordingSink::Rec& r : a.records()) KC_CHECK_EQ(r.phase, 'R');
    if (ra.cases.size() == 1) {   // the digest saw the same members, counted by the tags of the stepcompress_fill row
        KC_CHECK_EQ(ra.cases[0].first, 0);
        KC_CHECK_EQ(ra.cases[0].second.msgs, a.records().size());
        KC_CHECK_EQ(ra.cases[0].second.queue_step, static_cast<uint64_t>(sa.queue_steps));
        KC_CHECK_EQ(ra.cases[0].second.set_next_step_dir, 1u);
        KC_CHECK_EQ(ra.cases[0].second.steps, 240u);
    }
}

KC_TEST(replay_case_rows_reset_handles) {
    Tape t;
    t.ev("CASE", "\"id\":0");
    add_inline_setup(t);
    t.ev("READY");
    add_inline_move(t);
    t.ev("CASE", "\"id\":1");   // handle numbering starts again: "trapq:0" below is a new trapq
    add_inline_setup(t);
    add_inline_move(t);
    RecordingSink s;
    Run r = run(s, t.text);
    KC_CHECK_EQ(r.res.ok, true);
    KC_CHECK_EQ(r.res.error, "");
    KC_CHECK_EQ(r.cases.size(), 2u);   // the CASE row that opens the tape ends no case
    if (r.cases.size() == 2) {
        KC_CHECK_EQ(r.cases[0].first, 0);
        KC_CHECK_EQ(r.cases[1].first, 1);
        KC_CHECK_EQ(r.cases[0].second.msgs > 0, true);
        KC_CHECK_EQ(r.cases[0].second.msgs, r.cases[1].second.msgs);
        KC_CHECK_EQ(r.cases[0].second.d_pay_hex(), r.cases[1].second.d_pay_hex());   // the digest is reset between cases
        KC_CHECK_EQ(r.cases[0].second.d_full_hex(), r.cases[1].second.d_full_hex());
        KC_CHECK_EQ(r.cases[0].second.d_batch_hex(), r.cases[1].second.d_batch_hex());
    }
    size_t c0 = 0, c1 = 0;
    for (const RecordingSink::Rec& rec : s.records()) {
        if (rec.case_id == 0) c0++;
        else if (rec.case_id == 1) c1++;
        else { g_fail++; printf("FAIL %s:%d  record with case_id %lld\n", __FILE__, __LINE__, static_cast<long long>(rec.case_id)); }
    }
    KC_CHECK_EQ(c0 > 0, true);
    KC_CHECK_EQ(c0, c1);

    // an implicit case 0 before the first CASE row is reported; an empty tape is case 0 once
    Tape u;
    add_inline_setup(u);
    u.ev("READY");
    add_inline_move(u);
    u.ev("CASE", "\"id\":5");
    RecordingSink s2;
    Run r2 = run(s2, u.text);
    KC_CHECK_EQ(r2.res.ok, true);
    KC_CHECK_EQ(r2.cases.size(), 2u);
    if (r2.cases.size() == 2) {
        KC_CHECK_EQ(r2.cases[0].first, 0);
        KC_CHECK_EQ(r2.cases[1].first, 5);
        KC_CHECK_EQ(r2.cases[1].second.msgs, 0u);
    }
    RecordingSink s3;
    Run r3 = run(s3, Tape().text);
    KC_CHECK_EQ(r3.res.ok, true);
    KC_CHECK_EQ(r3.res.rows, 0u);
    KC_CHECK_EQ(r3.cases.size(), 1u);
    if (!r3.cases.empty()) KC_CHECK_EQ(r3.cases[0].second.d_pay_hex(), kEmptySha);
}

KC_TEST(replay_python_send_rows) {
    Tape t;
    t.fn("serialqueue_alloc", "7,102,0", "serialqueue:0");
    t.fn("serialqueue_alloc_commandqueue", "", "command_queue:0");
    t.ev("READY");
    t.fn("serialqueue_send", join({kSq0, "\"command_queue:0\"", "[8,29]", "2", "0", "0", "0"}));
    RecordingSink s;
    Run r = run(s, t.text);
    KC_CHECK_EQ(r.res.ok, true);
    KC_CHECK_EQ(r.res.error, "");
    KC_CHECK_EQ(s.records().size(), 1u);
    if (s.records().size() == 1) {
        const RecordingSink::Rec& rec = s.records()[0];
        KC_CHECK_EQ(rec.msg.bytes == std::vector<uint8_t>({8, 29}), true);
        KC_CHECK_EQ(rec.msg.from_python, true);
        KC_CHECK_EQ(rec.msg.min_clock, 0u);
        KC_CHECK_EQ(rec.msg.req_clock, 0u);
        KC_CHECK_EQ(rec.msg.notify_id, 0u);
        KC_CHECK_EQ(rec.phase, 'R');
    }
}

KC_TEST(replay_python_send_not_digested) {
    // with the send row before the flush
    Tape with;
    add_inline_setup(with);
    with.fn("serialqueue_alloc_commandqueue", "", "command_queue:0");
    with.ev("READY");
    with.fn("serialqueue_send", join({kSq0, "\"command_queue:0\"", "[8,29]", "2", "0", "0", "0"}));
    add_inline_move(with);
    RecordingSink sa;
    Run ra = run(sa, with.text);
    Tape without = inline_tape();
    RecordingSink sb;
    Run rb = run(sb, without.text);
    KC_CHECK_EQ(ra.res.ok, true);
    KC_CHECK_EQ(rb.res.ok, true);
    KC_CHECK_EQ(ra.cases.size(), 1u);
    KC_CHECK_EQ(rb.cases.size(), 1u);
    if (ra.cases.size() == 1 && rb.cases.size() == 1) {
        KC_CHECK_EQ(sa.records().size(), sb.records().size() + 1);
        KC_CHECK_EQ(ra.cases[0].second.msgs, sb.records().size());   // the batch members only
        KC_CHECK_EQ(ra.cases[0].second.d_pay_hex(), rb.cases[0].second.d_pay_hex());
        KC_CHECK_EQ(ra.cases[0].second.d_full_hex(), rb.cases[0].second.d_full_hex());
        KC_CHECK_EQ(ra.cases[0].second.d_batch_hex(), rb.cases[0].second.d_batch_hex());
    }
    // only the send row: the empty-stream digest
    Tape only;
    only.fn("serialqueue_alloc", "7,102,0", "serialqueue:0");
    only.fn("serialqueue_alloc_commandqueue", "", "command_queue:0");
    only.ev("READY");
    only.fn("serialqueue_send", join({kSq0, "\"command_queue:0\"", "[8,29]", "2", "0", "0", "0"}));
    RecordingSink sc;
    Run rc = run(sc, only.text);
    KC_CHECK_EQ(rc.res.ok, true);
    KC_CHECK_EQ(sc.records().size(), 1u);
    KC_CHECK_EQ(rc.cases.size(), 1u);
    if (rc.cases.size() == 1) {
        KC_CHECK_EQ(rc.cases[0].second.msgs, 0u);
        KC_CHECK_EQ(rc.cases[0].second.d_pay_hex(), kEmptySha);
    }
}

KC_TEST(replay_python_send_clocks_preclamp) {
    Tape t;
    t.fn("serialqueue_alloc", "7,102,0", "serialqueue:0");
    t.fn("serialqueue_alloc_commandqueue", "", "command_queue:0");
    t.ev("READY");
    t.fn("serialqueue_send", join({kSq0, "\"command_queue:0\"", "[28,7]", "2", "0", "2832712703", "0"}));
    RecordingSink s;
    Run r = run(s, t.text);
    KC_CHECK_EQ(r.res.ok, true);
    KC_CHECK_EQ(s.records().size(), 1u);
    if (s.records().size() == 1) {   // the shim's send_batch would clamp min_clock to req_clock - 2^31 = 685228... : serialqueue_send does not
        KC_CHECK_EQ(s.records()[0].msg.min_clock, 0u);
        KC_CHECK_EQ(s.records()[0].msg.req_clock, 2832712703u);
    }
}

KC_TEST(replay_exit_codes) {
    auto code = [](const Tape& t, std::string* err = nullptr, ReplayOptions opt = ReplayOptions()) {
        RecordingSink s;
        Run r = run(s, t.text, opt);
        if (err) *err = r.res.error;
        KC_CHECK_EQ(r.res.ok, r.res.exit_code == 0);
        return r.res.exit_code;
    };
    std::string err;
    {   // outside the replay set, unknown names, output buffers: 3
        Tape t;
        t.fn("corexy_stepper_alloc", "", "stepper_kinematics:0");
        KC_CHECK_EQ(code(t, &err), 3);
        KC_CHECK_EQ(err.find("row 0") != std::string::npos, true);
        KC_CHECK_EQ(err.find("corexy_stepper_alloc") != std::string::npos, true);
        Tape u;
        u.fn("stepcompress_alloc", "7", "stepcompress:0");
        u.fn("stepcompress_extract_old", join({kSc0, "{\"buf\":64}", "8", "0", "100"}));
        KC_CHECK_EQ(code(u, &err), 3);
        KC_CHECK_EQ(err.find("row 1") != std::string::npos, true);
        Tape v;
        v.fn("nosuch", "");
        KC_CHECK_EQ(code(v), 3);
        Tape w;
        w.fn("trapq_append", "{\"buf\":8}");   // a replayable function with an output buffer argument
        KC_CHECK_EQ(code(w), 3);
        Tape x;
        x.ev("MYSTERY");
        KC_CHECK_EQ(code(x), 3);
        Tape y;
        y.fn("serialqueue_get_stats", join({kSq0, "{\"buf\":4096}", "4096"}));
        KC_CHECK_EQ(code(y), 3);
    }
    {   // malformed tape: 4, with the row number
        Tape t;
        t.fn("stepcompress_alloc", "7", "stepcompress:0");
        t.raw("{\"n\":1,\"t\":\"0x0.0p+0\",\"fn\":\"trapq_al");   // truncated
        KC_CHECK_EQ(code(t, &err), 4);
        KC_CHECK_EQ(err.find("row 1") != std::string::npos, true);

        Tape h;   // a bad header
        h.text = "{\"tape\":2,\"scenario\":\"x\",\"dict_sha256\":\"x\"}\n";
        KC_CHECK_EQ(code(h), 4);
        Tape e;
        e.text = "";
        KC_CHECK_EQ(code(e), 4);

        Tape before;   // a handle used before its creation (the ordinal is above the next unused one)
        before.fn("trapq_alloc", "", "trapq:0");
        before.fn("trapq_append", join({"\"trapq:5\"", D(1.0), D(0.1), D(0.2), D(0.1), D(0), D(0), D(0), D(1), D(0), D(0), D(0), D(10), D(100)}));
        KC_CHECK_EQ(code(before, &err), 4);
        KC_CHECK_EQ(err.find("row 1") != std::string::npos, true);
        KC_CHECK_EQ(err.find("trapq:5") != std::string::npos, true);

        Tape never;   // a handle that was never created, ordinal 0
        never.fn("trapq_finalize_moves", join({kTq0, D(1.0), D(0.0)}));
        KC_CHECK_EQ(code(never), 4);

        Tape count;   // wrong argument count
        count.fn("trapq_alloc", "", "trapq:0");
        count.fn("trapq_finalize_moves", kTq0);
        KC_CHECK_EQ(code(count, &err), 4);
        KC_CHECK_EQ(err.find("row 1") != std::string::npos, true);

        Tape kind;   // a handle of the wrong struct
        kind.fn("trapq_alloc", "", "trapq:0");
        kind.fn("stepcompress_fill", join({kTq0, "4200", "22", "21"}));
        KC_CHECK_EQ(code(kind), 4);

        Tape len;   // an array and its length argument disagree
        len.fn("serialqueue_alloc", "7,102,0", "serialqueue:0");
        len.fn("serialqueue_alloc_commandqueue", "", "command_queue:0");
        len.fn("serialqueue_send", join({kSq0, "\"command_queue:0\"", "[8,29]", "3", "0", "0", "0"}));
        KC_CHECK_EQ(code(len), 4);

        Tape twice;   // one handle created twice
        twice.fn("trapq_alloc", "", "trapq:0");
        twice.fn("trapq_alloc", "", "trapq:0");
        KC_CHECK_EQ(code(twice), 4);

        Tape norow;   // neither ev nor fn
        norow.raw("{\"n\":0,\"t\":\"0x0.0p+0\"}");
        KC_CHECK_EQ(code(norow), 4);

        Tape range;   // a 32-bit argument above 2^32 - 1
        range.fn("stepcompress_alloc", "4294967296", "stepcompress:0");
        KC_CHECK_EQ(code(range), 4);

        Tape badhex;   // a double that is not a hex-float string
        badhex.fn("trapq_alloc", "", "trapq:0");
        badhex.fn("trapq_finalize_moves", join({kTq0, "1.0", D(0.0)}));
        KC_CHECK_EQ(code(badhex), 4);
    }
    {   // errorf from the vendored code: 1 unless allowed; the count is a delta
        ErrorfCatcher catcher;
        std::string words;
        for (int i = 0; i < 20; i++) words += (i ? "," : "") + std::string("2147483647");
        Tape t;
        t.fn("stepcompress_alloc", "7", "stepcompress:0");
        t.fn("stepcompress_fill", join({kSc0, "4200", "22", "21"}));
        t.fn("stepcompress_queue_msg", join({kSc0, "[" + words + "]", "20"}));   // five-byte words: 100 bytes, "Encode error"
        RecordingSink s1;
        Run r1 = run(s1, t.text);
        KC_CHECK_EQ(r1.res.errorf_count, 1u);
        KC_CHECK_EQ(r1.res.exit_code, 1);
        KC_CHECK_EQ(r1.res.ok, false);
        KC_CHECK_EQ(r1.cases.size(), 1u);   // the case ran to its end: its digest is delivered
        ReplayOptions allow;
        allow.allow_errorf = true;
        RecordingSink s2;
        Run r2 = run(s2, t.text, allow);
        KC_CHECK_EQ(r2.res.errorf_count, 1u);   // not 2: earlier errorf calls of the process do not count
        KC_CHECK_EQ(r2.res.exit_code, 0);
        KC_CHECK_EQ(r2.res.ok, true);
        KC_CHECK_EQ(catcher.lines.size(), 2u);
    }
    {   // dict_sha256: the header's value is compared with ReplayOptions::dict_sha256_hex
        const std::string aaa(64, 'a');
        ReplayOptions opt;
        opt.dict_sha256_hex = aaa;
        Tape t("x");
        add_inline_setup(t);
        KC_CHECK_EQ(code(t, &err, opt), 4);
        KC_CHECK_EQ(err, "dict_sha256 differs");
        KC_CHECK_EQ(code(t), 0);   // empty: no check
        Tape ok(aaa);
        add_inline_setup(ok);
        KC_CHECK_EQ(code(ok, &err, opt), 0);
    }
}

KC_TEST(replay_two_serialqueues_one_sink) {
    struct CountingSink : RecordingSink {
        int allocs = 0;
        uint32_t alloc_command_queue() override { allocs++; return RecordingSink::alloc_command_queue(); }
    };
    Tape t;
    t.fn("serialqueue_alloc", "7,102,0", "serialqueue:0");
    t.fn("serialqueue_alloc", "8,102,1", "serialqueue:1");   // W1's rpi queue: alive while the steppersync batches go through the first
    add_inline_setup(t, false);
    t.ev("READY");
    add_inline_move(t);
    t.fn("serialqueue_alloc_commandqueue", "", "command_queue:0");
    t.fn("serialqueue_send", join({"\"serialqueue:1\"", "\"command_queue:0\"", "[8,29]", "2", "0", "0", "0"}));
    CountingSink s;
    kc_shim_reset_ids();
    Run r = run(s, t.text);
    KC_CHECK_EQ(r.res.ok, true);
    KC_CHECK_EQ(r.res.error, "");

    kc_shim_reset_ids();
    RecordingSink one;
    Run r1 = run(one, inline_tape().text);   // the one-queue tape
    KC_CHECK_EQ(one.records().size() > 0, true);
    KC_CHECK_EQ(s.records().size(), one.records().size() + 1);
    StepSums ss = sums(s);
    KC_CHECK_EQ(ss.queue_step_count, 240);
    KC_CHECK_EQ(ss.set_dir, 1);
    KC_CHECK_EQ(count_py(s, false), one.records().size());   // none lost, all batch members from_python false
    KC_CHECK_EQ(count_py(s, true), 1u);
    if (!s.records().empty()) {
        const RecordingSink::Rec& last = s.records().back();
        KC_CHECK_EQ(last.msg.bytes == std::vector<uint8_t>({8, 29}), true);
        KC_CHECK_EQ(last.msg.from_python, true);
    }
    KC_CHECK_EQ(s.allocs, 1);   // one per serialqueue_alloc_commandqueue row; the steppersync's own queue never reaches the sink
    KC_CHECK_EQ(r.cases.size(), 1u);
    if (r.cases.size() == 1) KC_CHECK_EQ(r.cases[0].second.msgs, one.records().size());
    if (r.cases.size() == 1 && r1.cases.size() == 1) KC_CHECK_EQ(r.cases[0].second.d_pay_hex(), r1.cases[0].second.d_pay_hex());
}

// The W1 tape opens with three serialqueue_alloc_commandqueue rows, before any serialqueue_alloc: the queues are allocated through a private
// SinkQueue, McuSink::alloc_command_queue is called once per row in tape order, and a later send row finds its queue by handle.
KC_TEST(replay_commandqueue_before_serialqueue) {
    struct CountingSink : RecordingSink {
        int allocs = 0;
        uint32_t alloc_command_queue() override { allocs++; return RecordingSink::alloc_command_queue(); }
    };
    Tape t;
    for (int i = 0; i < 3; i++) t.fn("serialqueue_alloc_commandqueue", "", "command_queue:" + std::to_string(i));
    t.fn("serialqueue_alloc", "11,102,0", "serialqueue:0");
    t.ev("READY");
    t.fn("serialqueue_send", join({kSq0, "\"command_queue:2\"", "[8,29]", "2", "0", "0", "0"}));
    CountingSink s;
    Run r = run(s, t.text);
    KC_CHECK_EQ(r.res.ok, true);
    KC_CHECK_EQ(r.res.error, "");
    KC_CHECK_EQ(s.allocs, 3);
    KC_CHECK_EQ(s.records().size(), 1u);
    if (s.records().size() == 1) KC_CHECK_EQ(s.records()[0].msg.cq, 2u);   // the sink id of the third queue
}

// carried item 1 (contract amendment 85): the vendored kin_extruder.c reads in front of the trapq head sentinel when the first extruder move
// starts near print_time 1.0 with pressure advance; the replay's trapq has defined zero bytes there, so the digest cannot depend on the heap
KC_TEST(replay_trapq_heap_independent) {
    Tape t;
    t.fn("serialqueue_alloc", "7,102,0", "serialqueue:0");
    t.fn("stepcompress_alloc", "7", "stepcompress:0");
    t.fn("stepcompress_fill", join({kSc0, "4200", "22", "21"}));
    t.fn("stepcompress_set_invert_sdir", join({kSc0, "0"}));
    t.fn("extruder_stepper_alloc", "", "stepper_kinematics:0");
    t.fn("trapq_alloc", "", "trapq:0");
    t.fn("itersolve_set_trapq", join({kSk0, kTq0}));
    t.fn("itersolve_set_stepcompress", join({kSk0, kSc0, D(0.0025)}));
    t.fn("extruder_set_pressure_advance", join({kSk0, D(0.0), D(0.05), D(0.04)}));
    t.fn("steppersync_alloc", join({kSq0, "[" + kSc0 + "]", "1", "64"}), "steppersync:0");
    t.fn("steppersync_set_time", join({kSs0, D(0.0), D(168e6)}));
    t.ev("READY");
    add_inline_move(t);   // the first extruder move starts at print_time 1.0
    std::string pay, full, batch;
    uint64_t msgs = 0;
    for (int pass = 0; pass < 4; pass++) {
        // leave poisoned memory behind for the replay's allocations: blocks of every small size, filled with one byte, freed
        const unsigned char fill = pass == 0 ? 0x00 : pass == 1 ? 0xA5 : pass == 2 ? 0x5A : 0xFF;
        std::vector<void*> blocks;
        for (size_t sz = 16; sz <= 2048; sz += 16)
            for (int k = 0; k < 4; k++) {
                void* p = std::malloc(sz);
                if (p) { std::memset(p, fill, sz); blocks.push_back(p); }
            }
        for (void* p : blocks) std::free(p);

        RecordingSink s;
        Run r = run(s, t.text);
        KC_CHECK_EQ(r.res.ok, true);
        KC_CHECK_EQ(r.cases.size(), 1u);
        if (r.cases.size() != 1) return;
        const Digest& d = r.cases[0].second;
        if (pass == 0) {
            pay = d.d_pay_hex();
            full = d.d_full_hex();
            batch = d.d_batch_hex();
            msgs = d.msgs;
            KC_CHECK_EQ(msgs > 0, true);          // not vacuous: the move made steps
            KC_CHECK_EQ(d.steps > 0, true);
        } else {
            KC_CHECK_EQ(d.d_pay_hex(), pay);
            KC_CHECK_EQ(d.d_full_hex(), full);
            KC_CHECK_EQ(d.d_batch_hex(), batch);
            KC_CHECK_EQ(d.msgs, msgs);
        }
    }
}

// carried item 2: SinkQueue does not forward serialqueue_set_clock_est to McuSink; the replay does (the sink keeps the latest estimate, no M
// record shows it) and also gives it to the shim, which trdispatch_mcu_setup/start read back
KC_TEST(replay_clock_est_forwarded) {
    Tape t;
    t.fn("serialqueue_alloc", "7,102,0", "serialqueue:0");
    t.fn("serialqueue_set_clock_est", join({kSq0, D(168e6), D(1.5), "252000000", "252000100"}));
    t.fn("serialqueue_set_clock_est", join({kSq0, D(167999000.5), D(2.25), "504000000", "504000200"}));
    RecordingSink s;
    KC_CHECK_EQ(s.clock_est() == nullptr, true);
    Run r = run(s, t.text);
    KC_CHECK_EQ(r.res.ok, true);
    KC_CHECK_EQ(s.records().size(), 0u);
    const RecordingSink::ClockEst* e = s.clock_est();
    KC_CHECK_EQ(e != nullptr, true);
    if (e) {
        KC_CHECK_BITS_EQ(e->est_freq, 167999000.5);
        KC_CHECK_BITS_EQ(e->conv_time, 2.25);
        KC_CHECK_EQ(e->conv_clock, 504000000u);
        KC_CHECK_EQ(e->last_clock, 504000200u);
    }
}

// the trdispatch rows and the extra kinds of kinematics (input shaper, trapq_set_position) replay without errorf
KC_TEST(replay_trdispatch_and_shaper_rows) {
    ErrorfCatcher catcher;
    Tape t;
    t.fn("serialqueue_alloc", "7,102,0", "serialqueue:0");
    t.fn("serialqueue_set_clock_est", join({kSq0, D(168e6), D(0.0), "0", "0"}));
    t.fn("serialqueue_alloc_commandqueue", "", "command_queue:0");
    t.fn("trdispatch_alloc", "", "trdispatch:0");
    t.fn("trdispatch_mcu_alloc", join({"\"trdispatch:0\"", kSq0, "\"command_queue:0\"", "5", "40", "41", "42"}), "trdispatch_mcu:0");
    t.fn("trdispatch_mcu_setup", join({"\"trdispatch_mcu:0\"", "0", "168000000", "168000", "16800"}));
    t.fn("trdispatch_start", join({"\"trdispatch:0\"", "1"}));
    t.fn("trdispatch_stop", "\"trdispatch:0\"");
    t.fn("cartesian_stepper_alloc", "120", "stepper_kinematics:0");
    t.fn("input_shaper_alloc", "", "stepper_kinematics:1");
    t.fn("input_shaper_set_sk", join({"\"stepper_kinematics:1\"", kSk0}));
    t.fn("input_shaper_set_shaper_params", join({"\"stepper_kinematics:1\"", "120", "0", "[]", "[]"}));
    t.fn("input_shaper_get_step_generation_window", "\"stepper_kinematics:1\"");
    t.fn("trapq_alloc", "", "trapq:0");
    t.fn("trapq_set_position", join({kTq0, D(1.0), D(1), D(2), D(3)}));
    t.fn("itersolve_set_trapq", join({"\"stepper_kinematics:1\"", kTq0}));
    t.fn("itersolve_set_trapq", join({"\"stepper_kinematics:1\"", "null"}));
    RecordingSink s;
    Run r = run(s, t.text);
    KC_CHECK_EQ(r.res.error, "");
    KC_CHECK_EQ(r.res.ok, true);
    KC_CHECK_EQ(r.res.errorf_count, 0u);

    // a pressure-advance call on a cartesian kinematics object would be undefined behaviour: refused
    Tape bad;
    bad.fn("cartesian_stepper_alloc", "120", "stepper_kinematics:0");
    bad.fn("extruder_set_pressure_advance", join({kSk0, D(0.0), D(0.05), D(0.04)}));
    RecordingSink s2;
    Run r2 = run(s2, bad.text);
    KC_CHECK_EQ(r2.res.exit_code, 4);
}

// ---------------------------------------------------------------- the W1 tests (need the hand-off files of P0)

namespace {
bool exists(const std::string& p) { return std::ifstream(p).good(); }

// A missing input is a FAIL, never a skip (exit 77 counts as failure in every gate): these tests belong to G2, which runs on a tree that has
// P0's W1 files, and G1 selects its units by prefix without replay_. Before P0 is merged run the other replay_ tests by name.
bool require_file(const std::string& p) {
    if (exists(p)) return true;
    g_fail++;
    printf("FAIL %s:%d  missing input %s; the W1 tests need P0's hand-off files (host/test/kc/tape/w1.tape.jsonl, host/test/kc/ref/w1/m.jsonl); "
           "generate them with: kc_gate.sh G2 --only 2\n", __FILE__, __LINE__, p.c_str());
    return false;
}

const char* const kClassSNames[] = {"queue_step", "set_next_step_dir", "reset_step_clock"};
bool is_class_s(const MRec& r) {
    if (r.phase != 'R') return false;
    for (const char* n : kClassSNames) if (r.name == n) return true;
    return false;
}
}  // namespace

KC_TEST(replay_w1_class_s_equals_reference) {
    const std::string tape_path = kct::tape_dir() + "/w1.tape.jsonl", ref_path = kct::ref_dir() + "/w1/m.jsonl";
    if (!require_file(tape_path)) return;
    if (!require_file(ref_path)) return;

    std::ifstream tape(tape_path, std::ios::binary);
    RecordingSink sink;
    Digest dg;
    ReplayOptions opt;
    ReplayResult res = replay_tape(tape, sink, &dg, opt);
    KC_CHECK_EQ(res.error, "");
    KC_CHECK_EQ(res.ok, true);
    KC_CHECK_EQ(res.errorf_count, 0u);

    // through the M writer and reader, as kc_replay and kc_digest see it
    std::FILE* f = std::tmpfile();
    if (!f) { g_fail++; printf("FAIL %s:%d  tmpfile() failed\n", __FILE__, __LINE__); return; }
    write_m_jsonl(f, sink, skr2());
    std::fflush(f);
    std::rewind(f);
    std::string text;
    char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
    std::fclose(f);
    std::istringstream mine(text);
    std::vector<MRec> got, want;
    std::string err;
    KC_CHECK_EQ(read_m_jsonl(mine, got, &err), true);
    std::ifstream refin(ref_path, std::ios::binary);
    KC_CHECK_EQ(read_m_jsonl(refin, want, &err), true);

    std::vector<std::string> gs, ws;
    for (const MRec& r : got) if (is_class_s(r)) gs.push_back(r.bytes_hex);
    for (const MRec& r : want) if (is_class_s(r)) ws.push_back(r.bytes_hex);
    KC_CHECK_EQ(ws.size(), 5124u);
    KC_CHECK_EQ(gs.size(), ws.size());
    size_t first_diff = gs.size() < ws.size() ? gs.size() : ws.size();
    for (size_t i = 0; i < gs.size() && i < ws.size(); i++)
        if (gs[i] != ws[i]) { first_diff = i; break; }
    if (first_diff < gs.size() || first_diff < ws.size()) {
        g_fail++;
        printf("FAIL %s:%d  class S differs from the reference at S record %zu\n", __FILE__, __LINE__, first_diff);
    } else {
        g_pass++;
    }
}

KC_TEST(replay_cmdtext_vectors) {
    const std::string ref_path = kct::ref_dir() + "/w1/m.jsonl";
    if (!require_file(ref_path)) return;
    std::vector<nlohmann::json> recs = kct::read_jsonl(ref_path);
    const Dictionary& dict = skr2();
    size_t compared = 0, py_false = 0, py_true = 0;
    for (size_t k = 0; k < recs.size(); k++) {
        const nlohmann::json& r = recs[k];
        const std::string hex = r.at("bytes").get<std::string>();
        std::vector<uint8_t> bytes;
        for (size_t i = 0; i + 1 < hex.size(); i += 2) bytes.push_back(static_cast<uint8_t>(std::stoi(hex.substr(i, 2), nullptr, 16)));
        DecodedMsg dm;
        std::string err;
        if (!decode_payload(dict, bytes.data(), bytes.size(), dm, &err)) {
            g_fail++;
            printf("FAIL %s:%d  record %zu: decode_payload: %s\n", __FILE__, __LINE__, k, err.c_str());
            continue;
        }
        // the decoded text: `name k=v ...` as format_text, but a buffer argument as its lowercase hex string (contract amendment 63)
        std::string decoded = dm.def->name;
        for (const auto& kv : dm.args) {
            decoded += " " + kv.first + "=";
            if (kv.second.k == CmdValue::K::Int) decoded += std::to_string(kv.second.i);
            else if (kv.second.k == CmdValue::K::Str) decoded += kv.second.s;
            else {
                static const char hx[] = "0123456789abcdef";
                for (uint8_t b : kv.second.b) { decoded += hx[b >> 4]; decoded += hx[b & 15]; }
            }
        }
        const bool py = r.at("py").get<bool>();
        std::string expected;
        if (!py && r.contains("text")) {
            expected = r["text"].get<std::string>();   // a normalised file: the reference text, derived from the bytes
        } else {
            // py:true: rebuilt from name and args, an unsigned parameter reduced modulo 2^32 (decoded values are masked as parse masks them).
            // A raw file has no `text`; its py:false args were derived from the bytes, so the same rebuild applies and the reduction changes nothing.
            const MsgDef* def = dict.by_name(r.at("name").get<std::string>());
            expected = r.at("name").get<std::string>();
            const nlohmann::json& args = r.at("args");
            for (size_t i = 0; i < args.size(); i++) {
                const nlohmann::json& v = args[i].at(1);
                expected += " " + args[i].at(0).get<std::string>() + "=";
                const PT pt = def && i < def->params.size() ? def->params[i].type : PT::I32;
                const bool unsigned_pt = pt == PT::U32 || pt == PT::U16 || pt == PT::Byte;
                if (v.is_number_integer() && unsigned_pt)
                    expected += std::to_string(v.is_number_unsigned() ? static_cast<uint32_t>(v.get<uint64_t>()) : static_cast<uint32_t>(v.get<int64_t>()));
                else if (v.is_number_unsigned()) expected += std::to_string(v.get<uint64_t>());
                else if (v.is_number_integer()) expected += std::to_string(v.get<int64_t>());
                else expected += v.get<std::string>();
            }
        }
        compared++;
        (py ? py_true : py_false)++;
        if (decoded != expected) {
            g_fail++;
            printf("FAIL %s:%d  record %zu (py %d): decoded \"%s\" != expected \"%s\"\n", __FILE__, __LINE__, k, py ? 1 : 0, decoded.c_str(), expected.c_str());
        } else {
            g_pass++;
        }
    }
    printf("cmdtext compared=%zu py_false=%zu py_true=%zu\n", compared, py_false, py_true);
    KC_CHECK_EQ(py_false > 0, true);
    KC_CHECK_EQ(py_true > 0, true);
    KC_CHECK_EQ(compared, recs.size());
}
