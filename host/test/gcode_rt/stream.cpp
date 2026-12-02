// SPDX-License-Identifier: GPL-3.0-only
#include "stream.h"

#include <cstring>
#include <fstream>
#include <stdexcept>

namespace ph::gc::testkit {

namespace {

enum class Cls { Null, Bool, Int, Float, Str, Arr, Obj, Other };

Cls cls(const json& j) {
    if (j.is_null()) return Cls::Null;
    if (j.is_boolean()) return Cls::Bool;
    if (j.is_number_float()) return Cls::Float;
    if (j.is_number_integer()) return Cls::Int;  // signed and unsigned are one kind
    if (j.is_string()) return Cls::Str;
    if (j.is_array()) return Cls::Arr;
    if (j.is_object()) return Cls::Obj;
    return Cls::Other;
}

std::string dump(const json& j) { return j.dump(-1, ' ', false, json::error_handler_t::replace); }

}  // namespace

bool strict_equal(const json& a, const json& b) {
    Cls ca = cls(a);
    if (ca != cls(b)) return false;
    switch (ca) {
    case Cls::Null: return true;
    case Cls::Bool: return a.get<bool>() == b.get<bool>();
    case Cls::Float: return a.get<double>() == b.get<double>();
    case Cls::Int:
        if (a.is_number_unsigned() && b.is_number_unsigned()) return a.get<uint64_t>() == b.get<uint64_t>();
        if (a.is_number_unsigned() || b.is_number_unsigned()) {
            const json& s = a.is_number_unsigned() ? b : a;
            const json& u = a.is_number_unsigned() ? a : b;
            return s.get<int64_t>() >= 0 && static_cast<uint64_t>(s.get<int64_t>()) == u.get<uint64_t>();
        }
        return a.get<int64_t>() == b.get<int64_t>();
    case Cls::Str: return a.get_ref<const std::string&>() == b.get_ref<const std::string&>();
    case Cls::Arr:
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); i++)
            if (!strict_equal(a[i], b[i])) return false;
        return true;
    case Cls::Obj: {
        if (a.size() != b.size()) return false;
        auto ia = a.items().begin();
        auto ib = b.items().begin();
        for (; ia != a.items().end(); ++ia, ++ib) {
            if (ia.key() != ib.key()) return false;
            if (!strict_equal(ia.value(), ib.value())) return false;
        }
        return true;
    }
    case Cls::Other: break;
    }
    return a == b;
}

std::string normalize_message(const std::string& text) {
    size_t p = 0;
    if (text.compare(0, 3, "// ") == 0 || text.compare(0, 3, "!! ") == 0) p = 3;
    static const std::string kEval = "Error evaluating '";
    static const std::string kCmdErr = "gcode.CommandError: ";
    static const std::string kParse = "Unable to parse '";
    static const std::string kLit = "' as a literal: ";
    if (text.compare(p, kEval.size(), kEval) == 0) {
        size_t q = text.find("': ", p + kEval.size());
        if (q == std::string::npos) return text;
        size_t rest = q + 3;
        if (text.compare(rest, kCmdErr.size(), kCmdErr) == 0) return text;
        // an action_raise_error with an empty message: traceback.format_exception_only prints the class name alone
        if (text.compare(rest, kCmdErr.size() - 2, kCmdErr, 0, kCmdErr.size() - 2) == 0 &&
            (text.size() == rest + kCmdErr.size() - 2 || text[rest + kCmdErr.size() - 2] == '\n'))
            return text;
        return text.substr(0, rest) + "<engine error>";
    }
    if (text.compare(p, kParse.size(), kParse) == 0) {
        size_t q = text.find(kLit, p + kParse.size());
        if (q == std::string::npos) return text;
        return text.substr(0, q + kLit.size());
    }
    return text;
}

namespace {

json normalized(const json& ev) {
    if (!ev.is_object()) return ev;
    json out = ev;
    auto it = out.find("e");
    if (it == out.end() || !it->is_string()) return out;
    const std::string& kind = it->get_ref<const std::string&>();
    const char* field = kind == "say" ? "text" : (kind == "job" || kind == "timer") ? "error" : nullptr;
    if (field && out.contains(field) && out[field].is_string())
        out[field] = normalize_message(out[field].get<std::string>());
    return out;
}

}  // namespace

StreamDiff compare_streams(const std::vector<json>& golden, const std::vector<json>& got) {
    size_t n = golden.size() > got.size() ? golden.size() : got.size();
    for (size_t i = 0; i < n; i++) {
        bool hg = i < golden.size(), hh = i < got.size();
        if (hg && hh && strict_equal(normalized(golden[i]), normalized(got[i]))) continue;
        std::string d = "streams differ at index " + std::to_string(i) + " (golden has " +
                        std::to_string(golden.size()) + " events, got " + std::to_string(got.size()) + ")\n";
        d += "  golden: " + (hg ? dump(golden[i]) : std::string("<missing>")) + "\n";
        d += "  got:    " + (hh ? dump(got[i]) : std::string("<missing>")) + "\n";
        size_t from = i >= 3 ? i - 3 : 0;
        if (from < i) {
            d += "  the " + std::to_string(i - from) + " events before it (golden):\n";
            for (size_t k = from; k < i; k++) d += "    [" + std::to_string(k) + "] " + dump(golden[k]) + "\n";
        }
        return {false, d, i};
    }
    return {true, "", 0};
}

std::vector<json> read_jsonl(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<json> out;
    std::string line;
    size_t no = 0;
    while (std::getline(f, line)) {
        no++;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        try {
            out.push_back(json::parse(line));
        } catch (const std::exception& e) {
            throw std::runtime_error(path + ":" + std::to_string(no) + ": " + e.what());
        }
    }
    return out;
}

std::string hostsrc_path(const std::string& rel) {
    std::string self = __FILE__;
    static const char* kTail = "/test/gcode_rt/stream.cpp";
    size_t at = self.rfind(kTail);
    if (at == std::string::npos) throw std::runtime_error("hostsrc_path: cannot locate host/ from " + self);
    return self.substr(0, at) + "/" + rel;
}

}  // namespace ph::gc::testkit
