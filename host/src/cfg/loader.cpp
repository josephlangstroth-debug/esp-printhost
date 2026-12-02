// SPDX-License-Identifier: GPL-3.0-only
// Port of ConfigFileReader (klippy/configfile.py:148-232 at the pin) over a FileSource. The Python raises at the first error; this
// walker records it, skips the failing file or buffer and goes on (R29, plan decision 10), so every Error is reported in read order and
// the first K-class one is the one Python would have raised.
#include "ph/cfg/loader.h"

#include "ph/cfg/autosave.h"
#include "ph/cfg/glob.h"
#include "ph/cfg/path.h"
#include "ph/cfg/pyrules.h"
#include "ph/cfg/reader.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <set>

namespace ph::cfg {

int read_config_file(FileSource& fs, std::string_view vpath, const Limits& lim, std::string& data) {
    data.clear();
    std::string raw;
    int rc = fs.read(vpath, raw, lim.max_file_bytes);
    if (rc == kFsTooBig) return kReadTooBig;
    if (rc != kFsOk) return kReadOpenFailed;
    if (!utf8_valid(raw)) return kReadOpenFailed;  // the UnicodeDecodeError is caught by the bare except of read_config_file
    // universal newlines in place (the write index never passes the read index), so a file is never held twice
    size_t w = 0;
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\r') {
            raw[w++] = '\n';
            if (i + 1 < raw.size() && raw[i + 1] == '\n') ++i;
        } else {
            raw[w++] = raw[i];
        }
    }
    raw.resize(w);
    data = std::move(raw);
    return kReadOk;
}

namespace {

// Host issues of the reader into the report (B1). The limit codes are reported once per load (the store stays full after the first hit);
// every other code is listed up to kMaxListedPerCode times per load and the rest are counted into ONE closing summary diag, so a file
// of 50,000 non-ASCII names adds a bounded number of Diags (each is five strings of heap). The first issue of a load is never dropped.
constexpr size_t kMaxListedPerCode = 16;

struct IssueGate {
    std::set<std::string> seen_overflow;  // ph-limit-sections / -options / -text
    std::map<std::string, size_t> listed;
    struct Dropped { size_t n = 0; Origin first; };
    std::map<std::string, Dropped> dropped;

    bool admit(const HostIssue& h) {
        if (h.code == "ph-limit-sections" || h.code == "ph-limit-options" || h.code == "ph-limit-text") return seen_overflow.insert(h.code).second;
        size_t& n = listed[h.code];
        if (n >= kMaxListedPerCode) {
            Dropped& d = dropped[h.code];
            if (d.n == 0) d.first = h.where;
            d.n += h.count;
            return false;
        }
        ++n;
        return true;
    }
    void summarize(LoadReport& rep) {
        for (const auto& kv : dropped) {
            Diag d;
            d.code = kv.first;
            d.where = kv.second.first;
            d.text = "[host] " + std::to_string(kv.second.n) + " further " + kv.first + " issues are not listed";
            rep.add(std::move(d));
        }
        dropped.clear();
    }
};

struct Frame {
    std::string text, filename, abspath;
    uint16_t file = 0;
    size_t pos = 0;        // start of the next line of text
    bool more = true;      // data.split('\n') yields one more element
    uint32_t lineno = 1;   // true line of the next line
    // '\n'.join(buffer lines) lives inside `text` itself, at [bw, be): the lines are copied down over the part of the text that has been read
    // already (be never passes pos), so a file is held once, not twice.
    size_t bw = 0, be = 0;
    size_t buf_lines = 0;
    uint32_t buf_first = 1;
    std::vector<std::string> matches;
    size_t next = 0;
    uint32_t inc_line = 0;
};

// SECTCRE.match(line): '[' + greedy '.+' + ']'; header = line[1:rfind(']')]
bool match_header(std::string_view line, std::string_view& header) {
    if (line.empty() || line[0] != '[') return false;
    size_t close = line.rfind(']');
    if (close == std::string_view::npos || close < 2) return false;
    header = line.substr(1, close - 1);
    return true;
}

class Walker {
  public:
    Walker(FileSource& fs, ConfigStore& st, LoadReport& rep, const Limits& lim, LoadStats* stats) : fs_(fs), st_(st), rep_(rep), lim_(lim), stats_(stats) {}

    // `data` is taken by value-move: the top file is held once from here on (no copy of it is made)
    bool run(std::string&& data, std::string_view filename) {
        size_t errs_before = count_errors();
        Frame top;
        top.text = std::move(data);
        top.filename.assign(filename);
        top.abspath = py_abspath(filename);
        top.file = st_.add_file(filename);
        push(std::move(top));
        while (!stack_.empty()) {
            size_t fi = stack_.size() - 1;
            if (stack_[fi].next < stack_[fi].matches.size()) {
                std::string path = stack_[fi].matches[stack_[fi].next++];
                start_child(fi, path);
                continue;
            }
            if (!stack_[fi].more) {
                flush(stack_[fi]);
                open_text_ -= stack_[fi].text.size();
                stack_.pop_back();
                continue;
            }
            scan_lines(stack_[fi]);
        }
        gate_.summarize(rep_);
        return count_errors() == errs_before;
    }

  private:
    size_t count_errors() const {
        size_t n = 0;
        for (const Diag& d : rep_.diags)
            if (d.sev == Sev::Error) ++n;
        return n;
    }
    void host_diag(const char* code, Origin where, const std::string& text) {
        Diag d;
        d.code = code;
        d.where = where;
        d.text = "[host] " + text;
        rep_.add(std::move(d));
    }
    void klipper_diag(const char* code, Origin where, const std::string& text, bool inexact = false) {
        Diag d;
        d.code = code;
        d.where = where;
        d.klipper_text = text;
        d.text = text;
        d.inexact = inexact;
        rep_.add(std::move(d));
    }

    // append_fileconfig('\n'.join(buf), filename) and the reset of the buffer
    void flush(Frame& f) {
        if (f.be > f.bw) {
            ReadStatus rs = append_fileconfig(st_, lim_, std::string_view(f.text).substr(f.bw, f.be - f.bw), f.filename, f.file, f.buf_first);
            for (const HostIssue& h : rs.host) {
                if (!gate_.admit(h)) continue;  // one report per limit, not per buffer; the repeating codes are capped
                host_diag(h.code.c_str(), h.where, h.text);
            }
            if (rs.code == ReadStatus::ParsingError) klipper_diag("parse.errors", Origin{f.file, f.buf_first}, rs.text, rs.inexact);
            else if (rs.code == ReadStatus::MissingSectionHeader) klipper_diag("parse.no-section-header", Origin{f.file, f.buf_first}, rs.text, rs.inexact);
        }
        f.bw = f.be = f.pos;  // empty again, at the read position (be <= pos holds from here on)
        f.buf_lines = 0;
    }

    // Consume lines until an include header starts a glob, or the text ends.
    void scan_lines(Frame& f) {
        while (f.more) {
            size_t nl = f.text.find('\n', f.pos);
            std::string_view line;
            if (nl == std::string::npos) {
                line = std::string_view(f.text).substr(f.pos);
                f.more = false;
            } else {
                line = std::string_view(f.text).substr(f.pos, nl - f.pos);
                f.pos = nl + 1;
            }
            uint32_t L = f.lineno++;
            size_t h = line.find('#');
            if (h != std::string_view::npos) line = line.substr(0, h);
            std::string_view header;
            if (match_header(line, header) && header.substr(0, 8) == "include ") {
                flush(f);
                begin_include(f, py_strip(header.substr(8)), L);
                return;
            }
            if (f.buf_lines == 0) f.buf_first = L;
            if (f.buf_lines++ > 0) f.text[f.be++] = '\n';
            std::memmove(&f.text[f.be], line.data(), line.size());  // be + 1 <= start of this line: the lines before it ended with a consumed '\n'
            f.be += line.size();
        }
    }

    // _resolve_include up to the glob
    void begin_include(Frame& f, std::string_view spec, uint32_t L) {
        Origin where{f.file, L};
        std::string joined = py_join(py_dirname(f.filename), spec);
        if (joined.find('\0') != std::string::npos) {
            // Python: a magic pattern raises ValueError("embedded null byte") from scandir, a plain name is "does not exist"; no real path holds a NUL
            host_diag("ph-nul-in-path", where, "include path contains a NUL byte");
            return;
        }
        std::vector<std::string> m = glob_match(fs_, joined);
        if (m.empty() && !glob_has_magic(joined)) {
            klipper_diag("include.missing", where, "Include file '" + joined + "' does not exist");
            return;
        }
        std::sort(m.begin(), m.end());
        if (m.size() > lim_.max_glob_matches) {
            host_diag("ph-limit-glob", where, "include pattern '" + joined + "' matches " + std::to_string(m.size()) + " files, the limit is " + std::to_string(lim_.max_glob_matches));
            return;
        }
        f.matches = std::move(m);
        f.next = 0;
        f.inc_line = L;
    }

    // read_config_file + _parse_config's entry for one included file
    void start_child(size_t pi, const std::string& path) {
        Origin where{stack_[pi].file, stack_[pi].inc_line};
        if (stack_.size() + 1 > lim_.max_include_depth) {
            std::string chain;
            for (const Frame& s : stack_) chain += s.filename + " -> ";
            host_diag("ph-limit-depth", where, "include chain deeper than " + std::to_string(lim_.max_include_depth) + " files: " + chain + path);
            return;
        }
        if (st_.files().size() >= lim_.max_files_read || st_.files().size() >= 0xFFFF) {
            host_diag("ph-limit-files", where, "more than " + std::to_string(lim_.max_files_read) + " files read, '" + path + "' is not read");
            return;
        }
        uint16_t idx = st_.add_file(path);  // every read attempt is recorded, as the oracle records read_config_file calls
        std::string data;
        int rc = read_config_file(fs_, path, lim_, data);
        if (rc == kReadTooBig) {
            host_diag("ph-limit-file", where, "config file '" + path + "' is larger than " + std::to_string(lim_.max_file_bytes) + " bytes");
            return;
        }
        if (rc != kReadOk) {
            klipper_diag("file.open", where, "Unable to open config file " + path);
            return;
        }
        std::string abs = py_abspath(path);
        for (const Frame& s : stack_) {
            if (s.abspath == abs) {
                klipper_diag("include.recursive", where, "Recursive include of config file '" + path + "'");
                return;
            }
        }
        Frame c;
        c.text = std::move(data);
        c.filename = path;
        c.abspath = std::move(abs);
        c.file = idx;
        push(std::move(c));
    }

    void push(Frame&& f) {
        open_text_ += f.text.size();
        if (stats_ && open_text_ > stats_->peak_open_text_bytes) stats_->peak_open_text_bytes = open_text_;
        stack_.push_back(std::move(f));
    }

    FileSource& fs_;
    ConfigStore& st_;
    LoadReport& rep_;
    Limits lim_;
    LoadStats* stats_;
    size_t open_text_ = 0;
    std::vector<Frame> stack_;
    IssueGate gate_;
};

}  // namespace

bool build_fileconfig_with_includes(FileSource& fs, std::string_view data, std::string_view filename, ConfigStore& st, LoadReport& rep, const Limits& lim,
                                    LoadStats* stats) {
    return build_fileconfig_with_includes_moved(fs, std::string(data), filename, st, rep, lim, stats);
}

bool build_fileconfig_with_includes_moved(FileSource& fs, std::string&& data, std::string_view filename, ConfigStore& st, LoadReport& rep, const Limits& lim,
                                    LoadStats* stats) {
    Walker w(fs, st, rep, lim, stats);
    return w.run(std::move(data), filename);
}

namespace {

void issue_diags(LoadReport& rep, const ReadStatus& rs, IssueGate& gate) {
    for (const HostIssue& h : rs.host) {
        if (!gate.admit(h)) continue;
        Diag d;
        d.code = h.code;
        d.where = h.where;
        d.text = "[host] " + h.text;
        rep.add(std::move(d));
    }
}

}  // namespace

// ConfigAutoSave.load_main_config (configfile.py:301-313)
Loaded load_main_config(FileSource& fs, std::string_view main_path, const LoadOptions& opt) {
    Loaded out;
    auto st = std::make_shared<ConfigStore>(opt.limits);
    auto ast = std::make_shared<ConfigStore>(opt.limits);
    std::string path(main_path);
    if (path.empty() || path[0] != '/') path = py_join("/", path);
    std::string data;
    int rc = read_config_file(fs, path, opt.limits, data);
    if (rc == kReadOk) {
        // B2: the top text is held once. The split truncates `data` in place (no second copy) and the regular part moves into the walker.
        AutosaveSplit split = find_autosave_data_inplace(std::move(data));
        if (split.warning != 0) {
            Diag w;
            w.sev = Sev::Warn;
            w.code = split.warning == 1 ? "autosave.corrupt" : "autosave.modified";
            w.klipper_text = kAutosaveWarningText[split.warning];
            w.text = w.klipper_text;
            out.report.add(std::move(w));
            out.warnings.push_back(kAutosaveWarningText[split.warning]);
        }
        build_fileconfig_with_includes_moved(fs, std::move(split.regular), path, *st, out.report, opt.limits, &out.stats);
        out.autosave_found = !split.autosave.empty();
        std::string stripped = strip_duplicates(split.autosave, *st);
        // an error inside the block names the TOP file (the file is only a name here), line numbers count from the "\n..." text
        ast->add_file(path);
        IssueGate gate;
        ReadStatus rs = append_fileconfig(*ast, opt.limits, stripped, path, 0, 1);
        issue_diags(out.report, rs, gate);
        if (rs.code != ReadStatus::Ok) {
            Diag d;
            d.code = rs.code == ReadStatus::ParsingError ? "parse.errors" : "parse.no-section-header";
            d.where = Origin{0, 1};
            d.klipper_text = rs.text;
            d.text = rs.text;
            d.inexact = rs.inexact;
            out.report.add(std::move(d));
        } else {
            ReadStatus ms = append_fileconfig(*st, opt.limits, stripped, "*AUTOSAVE*", kAutosaveFile, 1);
            for (const Diag& d : out.report.diags)  // a limit already reported by the walker is not reported twice
                if (d.sev == Sev::Error) gate.seen_overflow.insert(d.code);
            issue_diags(out.report, ms, gate);
        }
        gate.summarize(out.report);
    } else {
        st->add_file(path);
        Diag d;
        Origin where{0, 0};
        if (rc == kReadTooBig) {
            d.code = "ph-limit-file";
            d.text = "[host] config file '" + path + "' is larger than " + std::to_string(opt.limits.max_file_bytes) + " bytes";
        } else {
            d.code = "file.open";
            d.klipper_text = "Unable to open config file " + path;
            d.text = d.klipper_text;
        }
        d.where = where;
        out.report.add(std::move(d));
    }
    out.stats.files_read = st->files().size();
    st->freeze();
    ast->freeze();
    out.config = st;
    out.autosave = ast;
    return out;
}

}  // namespace ph::cfg
