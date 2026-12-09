// SPDX-License-Identifier: GPL-3.0-only
// StatusVal (contract 4.1, D13, D19): the value of a get_status result. Implemented by T0.7 in host/src/kc/chan/status.cpp and frozen at HO-0.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace ph::kc {
// The value of a get_status result: the tree of Klipper's status dicts. Dict keeps INSERTION order (Python dict order); set() of an existing key keeps its place
// and takes the new value. Int and Real are different kinds (the S channel compares an int 0 and a real 0.0 as different values); a Bool is not an Int.
class StatusVal {
public:
    enum class Kind { None, Bool, Int, Float, Str, List, Dict };
    static StatusVal none();
    static StatusVal boolean(bool v);
    static StatusVal integer(int64_t v);
    static StatusVal real(double v);                         // kind Float (a Python real), encoded {"f": hex}
    static StatusVal str(std::string v);
    static StatusVal list();                                 // empty; push() fills it
    static StatusVal dict();                                 // empty; set() fills it
    static StatusVal coord(double x, double y, double z, double e);   // gcode.Coord: a List of four Floats with is_coord() true (plan 4's template bridge makes a named tuple of it)
    Kind kind() const;
    bool is_coord() const;
    StatusVal& push(StatusVal v);                            // List only (else std::logic_error)
    StatusVal& set(std::string key, StatusVal v);            // Dict only
    const std::vector<StatusVal>& items() const;             // List
    const std::vector<std::pair<std::string, StatusVal>>& entries() const;   // Dict, insertion order
    const StatusVal* find(std::string_view key) const;       // Dict; nullptr when absent
    bool as_bool() const; int64_t as_int() const; double as_real() const; const std::string& as_str() const;   // std::logic_error on a kind mismatch
private:
    Kind kind_ = Kind::None;
    bool bool_ = false; int64_t int_ = 0; double real_ = 0.; std::string str_; bool coord_ = false;
    std::vector<StatusVal> items_;
    std::vector<std::pair<std::string, StatusVal>> entries_;
};
}  // namespace ph::kc
