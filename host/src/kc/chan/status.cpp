// SPDX-License-Identifier: GPL-3.0-only
// StatusVal (contract 4.1): implemented by T0.7, frozen at HO-0. A kind mismatch (push on a non-List, set on a non-Dict, items or entries or find or an as_*
// accessor on another kind) is a std::logic_error: a caller that asks for the wrong kind has a bug, not a Klipper error.
#include <ph/kc/status.h>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

namespace {

const char* kind_name(StatusVal::Kind k) {
    switch (k) {
    case StatusVal::Kind::None: return "None";
    case StatusVal::Kind::Bool: return "Bool";
    case StatusVal::Kind::Int: return "Int";
    case StatusVal::Kind::Float: return "Float";
    case StatusVal::Kind::Str: return "Str";
    case StatusVal::Kind::List: return "List";
    case StatusVal::Kind::Dict: return "Dict";
    }
    return "?";
}

void need(StatusVal::Kind have, StatusVal::Kind want, const char* what) {
    if (have != want) throw std::logic_error(std::string("StatusVal::") + what + ": the value is a " + kind_name(have) + ", not a " + kind_name(want));
}

}  // namespace

StatusVal StatusVal::none() { return StatusVal(); }

StatusVal StatusVal::boolean(bool v) {
    StatusVal s;
    s.kind_ = Kind::Bool;
    s.bool_ = v;
    return s;
}

StatusVal StatusVal::integer(int64_t v) {
    StatusVal s;
    s.kind_ = Kind::Int;
    s.int_ = v;
    return s;
}

StatusVal StatusVal::real(double v) {
    StatusVal s;
    s.kind_ = Kind::Float;
    s.real_ = v;
    return s;
}

StatusVal StatusVal::str(std::string v) {
    StatusVal s;
    s.kind_ = Kind::Str;
    s.str_ = std::move(v);
    return s;
}

StatusVal StatusVal::list() {
    StatusVal s;
    s.kind_ = Kind::List;
    return s;
}

StatusVal StatusVal::dict() {
    StatusVal s;
    s.kind_ = Kind::Dict;
    return s;
}

StatusVal StatusVal::coord(double x, double y, double z, double e) {
    StatusVal s = list();
    s.coord_ = true;
    s.items_ = {real(x), real(y), real(z), real(e)};
    return s;
}

StatusVal::Kind StatusVal::kind() const { return kind_; }

bool StatusVal::is_coord() const { return coord_; }

StatusVal& StatusVal::push(StatusVal v) {
    need(kind_, Kind::List, "push");
    items_.push_back(std::move(v));
    return *this;
}

// a Python dict assignment: an existing key keeps its place and takes the new value, a new key goes to the end
StatusVal& StatusVal::set(std::string key, StatusVal v) {
    need(kind_, Kind::Dict, "set");
    for (auto& e : entries_) {
        if (e.first == key) {
            e.second = std::move(v);
            return *this;
        }
    }
    entries_.emplace_back(std::move(key), std::move(v));
    return *this;
}

const std::vector<StatusVal>& StatusVal::items() const {
    need(kind_, Kind::List, "items");
    return items_;
}

const std::vector<std::pair<std::string, StatusVal>>& StatusVal::entries() const {
    need(kind_, Kind::Dict, "entries");
    return entries_;
}

const StatusVal* StatusVal::find(std::string_view key) const {
    need(kind_, Kind::Dict, "find");
    for (const auto& e : entries_)
        if (e.first == key) return &e.second;
    return nullptr;
}

bool StatusVal::as_bool() const {
    need(kind_, Kind::Bool, "as_bool");
    return bool_;
}

int64_t StatusVal::as_int() const {
    need(kind_, Kind::Int, "as_int");
    return int_;
}

double StatusVal::as_real() const {
    need(kind_, Kind::Float, "as_real");
    return real_;
}

const std::string& StatusVal::as_str() const {
    need(kind_, Kind::Str, "as_str");
    return str_;
}

}  // namespace ph::kc
