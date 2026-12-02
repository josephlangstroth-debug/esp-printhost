#pragma once

#include "string.h"
#include "utils.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include <unordered_map>

namespace jinja {

struct value_t;
using value = std::shared_ptr<value_t>;

enum class value_kind {
    INTEGER,
    REAL,
    STRING,
    BOOLEAN,
    ARRAY,
    TUPLE,
    OBJECT,
    NONE,
    UNDEFINED,
    FUNCTION,
    KEYWORD
};
bool has_value_kind(const value_t * val, value_kind kind);

// Helper to check the type of a value
template<typename T>
struct extract_pointee {
    using type = T;
};
template<typename U>
struct extract_pointee<std::shared_ptr<U>> {
    using type = U;
};
template<typename T>
bool is_val(const value & ptr) {
    using PointeeType = typename extract_pointee<T>::type;
    return has_value_kind(ptr.get(), PointeeType::kind_id);
}
template<typename T>
bool is_val(const value_t * ptr) {
    using PointeeType = typename extract_pointee<T>::type;
    return has_value_kind(ptr, PointeeType::kind_id);
}
template<typename T, typename... Args>
std::shared_ptr<typename extract_pointee<T>::type> mk_val(Args&&... args) {
    using PointeeType = typename extract_pointee<T>::type;
    return std::make_shared<PointeeType>(std::forward<Args>(args)...);
}
template<typename T>
const typename extract_pointee<T>::type * cast_val(const value & ptr) {
    using PointeeType = typename extract_pointee<T>::type;
    return is_val<T>(ptr) ? static_cast<const PointeeType *>(ptr.get()) : nullptr;
}
template<typename T>
typename extract_pointee<T>::type * cast_val(value & ptr) {
    using PointeeType = typename extract_pointee<T>::type;
    return is_val<T>(ptr) ? static_cast<PointeeType *>(ptr.get()) : nullptr;
}
// End Helper


struct context; // forward declaration


//
// base value type
//

struct func_args; // function argument values

using func_hptr = value(const func_args &);
using func_handler = std::function<func_hptr>;
using func_builtins = std::map<std::string, func_handler>;

enum value_compare_op { eq, ge, gt, lt, ne };
bool value_compare(const value & a, const value & b, value_compare_op op);

struct value_t {
    const value_kind kind;

    // only used if ctx.is_get_stats = true
    struct stats_t {
        bool used = false;
        // ops can be builtin calls or operators: "array_access", "object_access"
        std::set<std::string> ops;
        // utility to recursively mark value and its children as used
        static void mark_used(const value & val, bool deep = false, int depth = 0);
    } stats;

    explicit value_t(value_kind kind) : kind(kind) {}
    value_t(const value_t &) = default;
    virtual ~value_t() = default;

    // Note: only for debugging and error reporting purposes
    virtual std::string type() const { return ""; }

    virtual int64_t as_int() const { throw_type_error("is not an int value"); }
    virtual double as_float() const { throw_type_error("is not a float value"); }
    virtual string as_string() const { throw_type_error("is not a string value"); }
    virtual bool as_bool() const { throw_type_error("is not a bool value"); }
    virtual const std::vector<value> & as_array() const { throw_type_error("is not an array value"); }
    virtual const std::vector<std::pair<value, value>> & as_ordered_object() const { throw_type_error("is not an object value"); }
    virtual value invoke(const func_args &) const { throw_type_error("is not a function value"); }
    virtual bool is_none() const { return false; }
    virtual bool is_undefined() const { return false; }
    virtual const func_builtins & get_builtins() const { throw_type_error("has no builtins"); }

    virtual value find(const value & key) {
        value missing;
        return at(key, missing);
    }
    virtual bool has_key(const value &) { throw_type_error("is not an object value"); }
    virtual void insert(const value & /* key */, const value & /* val */) { throw_type_error("is not an object value"); }
    virtual value & at(const value & /* key */, value & /* default_val */) { throw_type_error("is not an object value"); }
    virtual value & at(const value & /* key */) { throw_type_error("is not an object value"); }
    virtual value & at(const std::string & /* key */, value & /* default_val */) { throw_type_error("is not an object value"); }
    virtual value & at(const std::string & /* key */) { throw_type_error("is not an object value"); }
    virtual value & at(int64_t /* idx */, value & /* default_val */) { throw_type_error("is not an array value"); }
    virtual value & at(int64_t /* idx */) { throw_type_error("is not an array value"); }

    virtual bool is_numeric() const { return false; }
    virtual bool is_hashable() const { return false; }
    virtual bool is_immutable() const { return true; }
    virtual hasher unique_hash() const noexcept = 0;
    // TODO: C++20 <=> operator
    // NOTE: We are treating == as equivalent (for normal comparisons) and != as strict nonequal (for strict (is) comparisons)
    virtual bool operator==(const value_t & other) const { return equivalent(other); }
    virtual bool operator!=(const value_t & other) const { return nonequal(other); }

    // Note: only for debugging purposes
    virtual std::string as_repr() const { return as_string().str(); }

private:
    [[noreturn]] void throw_type_error(const char* expected) const {
        throw std::runtime_error(type() + " " + expected);
    }

protected:
    virtual bool equivalent(const value_t &) const = 0;
    virtual bool nonequal(const value_t & other) const { return !equivalent(other); }
};

inline bool has_value_kind(const value_t * val, value_kind kind) {
    return val && (val->kind == kind ||
                   (kind == value_kind::ARRAY && (val->kind == value_kind::TUPLE)));
}

//
// utils
//

const func_builtins & global_builtins();
// returns nullptr if input has no built-in named `name`
value find_builtin_func(context & ctx, const std::string & name, value & input);
// returns value_undefined(name) if not found and undef_on_missing is set, throws otherwise
value try_builtin_func(context & ctx, const std::string & name, value & input, bool undef_on_missing = false);
func_args bind_test_args(const std::string & test_name, const func_args & args);
value apply_filter_by_name(context & ctx, std::string filter_id, value input, const func_args & args);

std::string value_to_json_unit(const value & val, const std::string * unit, const std::string_view item_sep, const std::string_view key_sep, bool sort_keys);
std::string value_to_json(const value & val, int indent = -1, const std::string_view item_sep = ", ", const std::string_view key_sep = ": ", bool sort_keys = false);

// Python's repr() of a value (strings quoted the way Python quotes them, containers as [..], (..), {..})
std::string value_to_string_repr(const value & val);
// Python's str() of a value as `{ }` prints it: strings as they are, Undefined as empty, everything else as repr
std::string value_to_py_str(const value & val);
// a UTF-8 string as its code points (Python's str indexes, slices and measures in code points, not bytes)
std::vector<std::string> utf8_chars(const std::string & s);
// a float the way CPython prints it (shortest round-trip digits, 1e+16, 1e-05, inf, nan, -0.0)
std::string float_repr(double val);
bool py_cp_nonprintable(uint32_t cp);   // see value.cpp

struct not_implemented_exception : public std::runtime_error {
    not_implemented_exception(const std::string & msg) : std::runtime_error("NotImplemented: " + msg) {}
};

struct value_hasher {
    size_t operator()(const value & val) const noexcept {
        return val->unique_hash().digest();
    }
};

struct value_equivalence {
    bool operator()(const value & lhs, const value & rhs) const {
        return *lhs == *rhs;
    }
    bool operator()(const std::pair<value, value> & lhs, const std::pair<value, value> & rhs) const {
        return *(lhs.first) == *(rhs.first) && *(lhs.second) == *(rhs.second);
    }
};

struct value_equality {
    bool operator()(const value & lhs, const value & rhs) const {
        return !(*lhs != *rhs);
    }
};

//
// primitive value types
//

// double to int64, saturating and with nan as 0; a plain cast is undefined outside the int64 range
inline int64_t float_to_int(double v) {
    if (std::isnan(v)) {
        return 0;
    }
    if (v >= 9223372036854775808.0) {
        return INT64_MAX;
    }
    if (v <= -9223372036854775808.0) {
        return INT64_MIN;
    }
    return static_cast<int64_t>(v);
}

// Python compares an int and a float EXACTLY (no conversion of the int to a double): -1 if i < d, 0, 1 if i > d, 2 if d is nan
inline int cmp_int_double(int64_t i, double d) {
    if (std::isnan(d)) return 2;
    if (d >= 9223372036854775808.0) return -1;
    if (d < -9223372036854775808.0) return 1;
    const double t = std::trunc(d);
    const int64_t ti = static_cast<int64_t>(t);
    if (i < ti) return -1;
    if (i > ti) return 1;
    const double f = d - t;
    return f > 0 ? -1 : f < 0 ? 1 : 0;
}

struct value_int_t : public value_t {
    static constexpr auto kind_id = value_kind::INTEGER;
    int64_t val_int;
    double val_flt;
    value_int_t(int64_t v) : value_t(kind_id) {
        val_int = v;
        val_flt = static_cast<double>(v);   // rounded to nearest, as Python's int -> float for a value above 2**53
    }
    virtual std::string type() const override { return "Integer"; }
    virtual int64_t as_int() const override { return val_int; }
    virtual double as_float() const override { return val_flt; }
    virtual string as_string() const override { return std::to_string(val_int); }
    virtual bool as_bool() const override {
        return val_int != 0;
    }
    virtual const func_builtins & get_builtins() const override;
    virtual bool is_numeric() const override { return true; }
    virtual bool is_hashable() const override { return true; }
    virtual hasher unique_hash() const noexcept override {
        return hasher(typeid(*this))
            .update(&val_int, sizeof(val_int))
            .update(&val_flt, sizeof(val_flt));
    }
protected:
    virtual bool equivalent(const value_t & other) const override {
        if (!other.is_numeric()) return false;
        if (other.kind == value_kind::REAL) return cmp_int_double(val_int, other.as_float()) == 0;
        return val_int == other.as_int();
    }
    virtual bool nonequal(const value_t & other) const override {
        return !(kind == other.kind && val_int == other.as_int());
    }
};
using value_int = std::shared_ptr<value_int_t>;


struct value_float_t : public value_t {
    static constexpr auto kind_id = value_kind::REAL;
    int64_t val_int;
    double val_flt;
    value_float_t(double v) : value_t(kind_id) {
        val_flt = v;
        val_int = std::isfinite(v) ? float_to_int(v) : 0;
    }
    virtual std::string type() const override { return "Float"; }
    virtual double as_float() const override { return val_flt; }
    virtual int64_t as_int() const override { return val_int; }
    virtual string as_string() const override {
        return float_repr(val_flt);
    }
    virtual bool as_bool() const override {
        return val_flt != 0.0;
    }
    virtual const func_builtins & get_builtins() const override;
    virtual bool is_numeric() const override { return true; }
    virtual bool is_hashable() const override { return true; }
    virtual hasher unique_hash() const noexcept override {
        if (static_cast<double>(val_int) == val_flt) {
            return value_int_t(val_int).unique_hash();
        } else {
            return hasher(typeid(*this))
                .update(&val_int, sizeof(val_int))
                .update(&val_flt, sizeof(val_flt));
        }
    }
protected:
    virtual bool equivalent(const value_t & other) const override {
        if (!other.is_numeric()) return false;
        if (other.kind == value_kind::REAL) return val_flt == other.as_float();
        return cmp_int_double(other.as_int(), val_flt) == 0;
    }
    virtual bool nonequal(const value_t & other) const override {
        return !(kind == other.kind && val_flt == other.as_float());
    }
};
using value_float = std::shared_ptr<value_float_t>;


struct value_string_t : public value_t {
    static constexpr auto kind_id = value_kind::STRING;
    string val_str;
    value_string_t() : value_t(kind_id) {}
    value_string_t(const std::string & v) : value_t(kind_id), val_str(v) {}
    value_string_t(const string & v) : value_t(kind_id), val_str(v) {}
    value_string_t(string && v) : value_t(kind_id), val_str(std::move(v)) {}
    virtual std::string type() const override { return "String"; }
    virtual string as_string() const override { return val_str; }
    virtual std::string as_repr() const override {
        std::ostringstream ss;
        for (const auto & part : val_str.parts) {
            ss << (part.is_input ? "INPUT: " : "TMPL:  ") << part.val << "\n";
        }
        return ss.str();
    }
    virtual bool as_bool() const override {
        return !val_str.empty();
    }
    virtual const func_builtins & get_builtins() const override;
    virtual bool is_hashable() const override { return true; }
    virtual hasher unique_hash() const noexcept override {
        const auto type_hash = typeid(*this).hash_code();
        auto hash = hasher();
        hash.update(&type_hash, sizeof(type_hash));
        val_str.hash_update(hash);
        return hash;
    }
    void mark_input() {
        val_str.mark_input();
    }
protected:
    virtual bool equivalent(const value_t & other) const override {
        return kind == other.kind && val_str.equals(static_cast<const value_string_t &>(other).val_str);
    }
};
using value_string = std::shared_ptr<value_string_t>;


struct value_bool_t : public value_t {
    static constexpr auto kind_id = value_kind::BOOLEAN;
    int64_t val_int;
    double val_flt;
    value_bool_t(bool v) : value_t(kind_id) {
        val_int = static_cast<int64_t>(v);
        val_flt = static_cast<double>(v);
    }
    virtual std::string type() const override { return "Boolean"; }
    virtual int64_t as_int() const override { return val_int; }
    virtual double as_float() const override { return val_flt; }
    virtual bool as_bool() const override { return val_int; }
    virtual string as_string() const override { return std::string(val_int ? "True" : "False"); }
    virtual const func_builtins & get_builtins() const override;
    virtual bool is_numeric() const override { return true; }
    virtual bool is_hashable() const override { return true; }
    virtual hasher unique_hash() const noexcept override {
        return value_int_t(val_int).unique_hash();
    }
protected:
    virtual bool equivalent(const value_t & other) const override {
        return other.is_numeric() && val_int == other.as_int() && val_flt == other.as_float();
    }
    virtual bool nonequal(const value_t & other) const override {
        return !(kind == other.kind && val_int == other.as_int());
    }
};
using value_bool = std::shared_ptr<value_bool_t>;


struct value_array_t : public value_t {
    static constexpr auto kind_id = value_kind::ARRAY;
    std::vector<value> val_arr;
    // What Python object this array stands for. A plain list is SEQ_LIST. The others exist because Jinja2 2.11 returns them
    // from filters and methods and they behave differently from a list: a generator (|select, |map, ... : always true, one
    // pass only, no len, no subscript), a dict view (d.keys(): has len, not subscriptable, not a sequence), a range
    // (has len and subscripts, but is not equal to a list). A tuple is a separate class and is always SEQ_LIST here.
    enum seq_t : uint8_t { SEQ_LIST = 0, SEQ_GENERATOR, SEQ_DICT_VIEW, SEQ_RANGE };
    seq_t seq = SEQ_LIST;
    int64_t aux[3] = {0, 0, 0};   // a range: start, stop, step; a dict view: aux[0] is 0 keys, 1 values, 2 items; a generator: which one (gen_name)
    value src;                    // a dict view: the dict it looks at (views are live in Python: they follow later changes of the dict)
    mutable bool lazy = false;    // a long range whose elements are not built until something needs them
    // the elements of a view or a long range are made on demand
    // a generator made by |select, |map, ... : Jinja2's are generators that read their source when they are first consumed, so the
    // work is kept here until something asks for the items (as_array, take_all); it fills val_arr
    mutable std::function<void(value_array_t &)> pending;
    void sync() const { if ((seq == SEQ_DICT_VIEW && src) || lazy || pending) sync_impl(); }
    void sync_impl() const;       // value.cpp
    int64_t range_len() const;    // the number of items of a range, without building them (saturated at INT64_MAX)
    __int128 range_len128() const;   // the exact number: range(5, -2**63 + 1, -1) has more than INT64_MAX items

    value_array_t() : value_t(kind_id) {}
    value_array_t(value & v) : value_t(kind_id), val_arr(v->as_array()) {}
    value_array_t(std::vector<value> && arr) : value_t(kind_id), val_arr(std::move(arr)) {}
    value_array_t(const std::vector<value> & arr) : value_t(kind_id), val_arr(arr) {}
    void reverse() {
        if (is_immutable()) {
            throw std::runtime_error("Attempting to modify immutable type");
        }
        std::reverse(val_arr.begin(), val_arr.end());
    }
    void push_back(const value & val) {
        if (is_immutable()) {
            throw std::runtime_error("Attempting to modify immutable type");
        }
        val_arr.push_back(val);
    }
    void push_back(value && val) {
        if (is_immutable()) {
            throw std::runtime_error("Attempting to modify immutable type");
        }
        val_arr.push_back(std::move(val));
    }
    value pop_at(int64_t index) {
        if (is_immutable()) {
            throw std::runtime_error("Attempting to modify immutable type");
        }
        if (index < 0) {
            index = static_cast<int64_t>(val_arr.size()) + index;
        }
        if (index < 0 || index >= static_cast<int64_t>(val_arr.size())) {
            throw std::runtime_error("Index " + std::to_string(index) + " out of bounds for array of size " + std::to_string(val_arr.size()));
        }
        value val = val_arr.at(static_cast<size_t>(index));
        val_arr.erase(val_arr.begin() + index);
        return val;
    }
    virtual std::string type() const override { return "Array"; }
    virtual bool is_immutable() const override { return false; }
    virtual const std::vector<value> & as_array() const override { sync(); return val_arr; }
    virtual string as_string() const override {
        if (!(seq == SEQ_RANGE && lazy) && seq != SEQ_GENERATOR) sync();   // printing a generator does not run it
        const bool immutable = is_immutable();
        std::ostringstream ss;
        if (seq == SEQ_GENERATOR) {   // the address cannot match CPython's; the text has its length and shape
            static const char * const names[] = {"<generator object select_or_reject at 0x7f0000000000>", "<generator object do_map at 0x7f0000000000>",
                "<generator object do_batch at 0x7f0000000000>", "<generator object do_slice at 0x7f0000000000>", "<generator object do_unique at 0x7f0000000000>",
                "<list_reverseiterator object at 0x7f0000000000>", "<reversed object at 0x7f0000000000>", "<range_iterator object at 0x7f0000000000>",
                "<dict_reversekeyiterator object at 0x7f0000000000>", "<dict_reversevalueiterator object at 0x7f0000000000>",
                "<dict_reverseitemiterator object at 0x7f0000000000>"};
            const int64_t k = aux[0] >= 0 && aux[0] < 11 ? aux[0] : 0;
            return string(std::string(names[k]));
        }
        if (seq == SEQ_RANGE) {
            ss << "range(" << aux[0] << ", " << aux[1];
            if (aux[2] != 1) ss << ", " << aux[2];
            ss << ")";
            return ss.str();
        }
        if (seq == SEQ_DICT_VIEW) ss << (aux[0] == 0 ? "dict_keys(" : aux[0] == 1 ? "dict_values(" : "dict_items(");
        ss << (immutable ? "(" : "[");
        for (size_t i = 0; i < val_arr.size(); i++) {
            if (i > 0) ss << ", ";
            value val = val_arr.at(i);
            ss << value_to_string_repr(val);
        }
        if (immutable && val_arr.size() == 1) {
            ss << ",";
        }
        ss << (immutable ? ")" : "]");
        if (seq == SEQ_DICT_VIEW) ss << ")";
        return ss.str();
    }
    virtual bool as_bool() const override {
        if (seq == SEQ_GENERATOR) return true;   // a generator object is true, even an empty or unstarted one
        if (seq == SEQ_RANGE && lazy) return range_len() > 0;
        sync();
        return !val_arr.empty();   // a generator object is always true, even an empty one
    }
    virtual value & at(int64_t index, value & default_val) override {
        sync();
        if (index < 0) {
            index += val_arr.size();
        }
        if (index < 0 || static_cast<size_t>(index) >= val_arr.size()) {
            return default_val;
        }
        return val_arr[index];
    }
    virtual value & at(int64_t index) override {
        sync();
        if (index < 0) {
            index += val_arr.size();
        }
        if (index < 0 || static_cast<size_t>(index) >= val_arr.size()) {
            throw std::runtime_error("Index " + std::to_string(index) + " out of bounds for array of size " + std::to_string(val_arr.size()));
        }
        return val_arr[index];
    }
    virtual value & at(const value & index, value & default_val) override {
        if (!is_val<value_int>(index) && !is_val<value_bool>(index)) {
            return default_val;
        }
        return at(index->as_int(), default_val);
    }
    virtual const func_builtins & get_builtins() const override;
    virtual bool is_hashable() const override {
        sync();
        if (std::all_of(val_arr.begin(), val_arr.end(), [&](auto & val) -> bool {
            return val->is_immutable() && val->is_hashable();
        })) {
            return true;
        }
        return false;
    }
    virtual hasher unique_hash() const noexcept override {
        auto hash = hasher(typeid(*this));
        sync();
        for (const auto & val : val_arr) {
            // must use digest to prevent problems from "concatenation" property of hasher
            // for ex. hash of [ "ab", "c" ] should be different from [ "a", "bc" ]
            const size_t val_hash = val->unique_hash().digest();
            hash.update(&val_hash, sizeof(size_t));
        }
        return hash;
    }
protected:
    explicit value_array_t(value_kind kind) : value_t(kind) {}

    virtual bool equivalent(const value_t & other) const override {
        sync();
        return kind == other.kind && is_hashable() && other.is_hashable() && std::equal(val_arr.begin(), val_arr.end(), other.as_array().begin(), other.as_array().end(), value_equivalence());
    }
};
using value_array = std::shared_ptr<value_array_t>;

// the Python class behind an array value (SEQ_LIST for everything that is not a value_array_t or is a plain list/tuple)
inline value_array_t::seq_t array_seq(const value_t * v) {
    if (v && v->kind == value_kind::ARRAY) return static_cast<const value_array_t *>(v)->seq;
    return value_array_t::SEQ_LIST;
}
inline value_array_t::seq_t array_seq(const value & v) { return array_seq(v.get()); }
// the same elements as a fresh plain list (a generator is emptied: one pass only)
value py_take_all(const value & v);
// is `name` a filter / test of Jinja2 2.11 (the parser rejects the others)
bool kj_filter_known(const std::string & name);
bool kj_test_known(const std::string & name);


struct value_tuple_t : public value_array_t {
    static constexpr auto kind_id = value_kind::TUPLE;
    std::vector<std::string> field_names;   // a namedtuple (the pairs |groupby yields: grouper, list); empty for a plain tuple
    value_tuple_t(value & v) : value_array_t(kind_id) {
        val_arr = v->as_array();
    }
    value_tuple_t(std::vector<value> && arr) : value_array_t(kind_id) {
        val_arr = std::move(arr);
    }
    value_tuple_t(const std::vector<value> & arr) : value_array_t(kind_id) {
        val_arr = arr;
    }
    value_tuple_t(const std::pair<value, value> & pair) : value_array_t(kind_id) {
        val_arr.push_back(pair.first);
        val_arr.push_back(pair.second);
    }
    virtual std::string type() const override { return "Tuple"; }
    virtual bool is_immutable() const override { return true; }
};
using value_tuple = std::shared_ptr<value_tuple_t>;


// true when `v` hashes in Python but this value model cannot store it as a dict key: a range, a generator, a values() view, or a
// tuple whose items are all hashable and at least one of them is such an object
inline bool kj_hashes_but_unstorable(const value & v) {
    if (v->kind == value_kind::TUPLE) {
        bool any = false;
        for (const auto & it : v->as_array()) {
            if (kj_hashes_but_unstorable(it)) any = true;
            else if (!(it->is_immutable() && it->is_hashable())) return false;
        }
        return any;
    }
    if (v->kind != value_kind::ARRAY) return false;
    const auto sq = array_seq(v);
    if (sq == value_array_t::SEQ_RANGE || sq == value_array_t::SEQ_GENERATOR ||
        (sq == value_array_t::SEQ_DICT_VIEW && static_cast<const value_array_t *>(v.get())->aux[0] == 1)) return true;
    return false;
}

struct value_object_t : public value_t {
    static constexpr auto kind_id = value_kind::OBJECT;
    std::vector<std::pair<value, value>> val_obj;
    std::unordered_map<value, size_t, value_hasher, value_equivalence> key_index; // key -> index in val_obj
    bool has_builtins = true; // context and loop objects do not have builtins
    bool is_namespace = false; // the result of namespace(): attributes only, always true, not iterable, equal only to itself
    bool is_status = false;    // Klipper's GetStatusWrapper (the `printer` variable): item access, `in` and iteration only; no methods, no len, not a mapping
    bool is_loop = false;      // the `loop` variable of a for loop: prints as <LoopContext 1/3>
    // the `loop` object only: called with the attribute name (or "" for all of them) before one is read, to work out the ones that
    // need the iterator (length, revindex, last, nextitem: Jinja2 takes the item out of the iterator when they are read)
    std::function<void(const std::string &)> on_read;
    void touch(const value & key) {
        if (on_read && key && key->kind == value_kind::STRING) on_read(key->as_string().str());
    }
    value val_call;           // set on the `loop` object of a `recursive` for loop: calling the object calls this function
    value_object_t() : value_t(kind_id) {}
    value_object_t(value & v) : value_t(kind_id) {
        val_obj = v->as_ordered_object();
        for (size_t i = 0; i < val_obj.size(); i++) {
            key_index[val_obj[i].first] = i;
        }
    }
    value_object_t(const std::map<value, value> & obj) : value_t(kind_id) {
        for (const auto & pair : obj) {
            insert(pair.first, pair.second);
        }
    }
    value_object_t(const std::vector<std::pair<value, value>> & obj) : value_t(kind_id) {
        for (const auto & pair : obj) {
            insert(pair.first, pair.second);
        }
    }
    void insert(const std::string & key, const value & val) {
        insert(mk_val<value_string>(key), val);
    }
    virtual std::string type() const override { return "Object"; }
    virtual bool is_immutable() const override { return false; }
    virtual const std::vector<std::pair<value, value>> & as_ordered_object() const override { if (on_read) on_read(""); return val_obj; }
    virtual string as_string() const override {
        std::ostringstream ss;
        if (is_loop) {
            if (on_read) on_read("length");
            ss << "<LoopContext " << val_obj[key_index.at(mk_val<value_string>("index"))].second->as_repr() << "/" << val_obj[key_index.at(mk_val<value_string>("length"))].second->as_repr() << ">";
            return ss.str();
        }
        if (is_status) return string(std::string("<gcode_macro.GetStatusWrapper object at 0x7f0000000000>"));
        if (is_namespace) ss << "<Namespace ";
        ss << "{";
        for (size_t i = 0; i < val_obj.size(); i++) {
            if (i > 0) ss << ", ";
            auto & [key, val] = val_obj.at(i);
            ss << value_to_string_repr(key) << ": " << value_to_string_repr(val);
        }
        ss << "}";
        if (is_namespace) ss << ">";
        return ss.str();
    }
    virtual bool as_bool() const override {
        return is_namespace || is_status || !val_obj.empty();
    }
    virtual bool has_key(const value & key) override {
        // a range, a generator and a values() view hash in Python (so `range(2) in {1: 2}` is False, also inside a tuple), but
        // insert() refuses them as keys here, so no dict holds one
        if (kj_hashes_but_unstorable(key)) return false;
        if (!key->is_immutable() || !key->is_hashable()) {
            throw std::runtime_error("TypeError: unhashable type: " + key->type());
        }
        touch(key);
        return key_index.find(key) != key_index.end();
    }
    virtual void insert(const value & key, const value & val) override {
        if (is_immutable()) {
            throw std::runtime_error("Attempting to modify immutable type");
        }
        if (!key->is_immutable() || !key->is_hashable()) {
            throw std::runtime_error("TypeError: unhashable type: " + key->type());
        }
        const auto entry = key_index.try_emplace(key, val_obj.size());
        if (entry.second) {
            val_obj.push_back({key, val});
        } else {
            val_obj[entry.first->second].second = val;
        }
    }
    virtual value & at(const value & key, value & default_val) override {
        if (!key->is_immutable() || !key->is_hashable()) {
            throw std::runtime_error("TypeError: unhashable type: " + key->type());
        }
        touch(key);
        const auto found = key_index.find(key);
        return found == key_index.end() ? default_val : val_obj[found->second].second;
    }
    virtual value & at(const value & key) override {
        if (!has_key(key)) {
            throw std::runtime_error("Key '" + key->as_string().str() + "' not found in value of type " + type());
        }
        return val_obj[key_index.at(key)].second;
    }
    virtual value & at(const std::string & key, value & default_val) override {
        value key_val = mk_val<value_string>(key);
        return at(key_val, default_val);
    }
    virtual value & at(const std::string & key) override {
        value key_val = mk_val<value_string>(key);
        return at(key_val);
    }
    // remove a key (dict.pop, del d[k]); false when it is not there. The positions after it move up by one
    bool erase(const value & key) {
        const auto it = key_index.find(key);
        if (it == key_index.end()) {
            return false;
        }
        const size_t idx = it->second;
        val_obj.erase(val_obj.begin() + static_cast<std::ptrdiff_t>(idx));
        key_index.erase(it);
        for (auto & kv : key_index) {
            if (kv.second > idx) {
                kv.second--;
            }
        }
        return true;
    }
    void clear() {
        val_obj.clear();
        key_index.clear();
    }
    virtual const func_builtins & get_builtins() const override;
    virtual bool is_hashable() const override {
        if (std::all_of(val_obj.begin(), val_obj.end(), [&](auto & pair) -> bool {
            const auto & val = pair.second;
            return val->is_immutable() && val->is_hashable();
        })) {
            return true;
        }
        return false;
    }
    virtual hasher unique_hash() const noexcept override {
        auto hash = hasher(typeid(*this));
        for (const auto & [key, val] : val_obj) {
            // must use digest to prevent problems from "concatenation" property of hasher
            // for ex. hash of key="ab", value="c" should be different from key="a", value="bc"
            const size_t key_hash = key->unique_hash().digest();
            const size_t val_hash = val->unique_hash().digest();
            hash.update(&key_hash, sizeof(key_hash));
            hash.update(&val_hash, sizeof(val_hash));
        }
        return hash;
    }
protected:
    virtual bool equivalent(const value_t & other) const override {
        return kind == other.kind && is_hashable() && other.is_hashable() && std::equal(val_obj.begin(), val_obj.end(), other.as_ordered_object().begin(), other.as_ordered_object().end(), value_equivalence());
    }
};
using value_object = std::shared_ptr<value_object_t>;

//
// none and undefined types
//

struct value_none_t : public value_t {
    static constexpr auto kind_id = value_kind::NONE;
    value_none_t() : value_t(kind_id) {}
    virtual std::string type() const override { return "None"; }
    virtual bool is_none() const override { return true; }
    virtual bool as_bool() const override { return false; }
    virtual string as_string() const override { return string(type()); }
    virtual std::string as_repr() const override { return type(); }
    virtual const func_builtins & get_builtins() const override;
    virtual bool is_hashable() const override { return true; }
    virtual hasher unique_hash() const noexcept override {
        return hasher(typeid(*this));
    }
protected:
    virtual bool equivalent(const value_t & other) const override {
        return kind == other.kind;
    }
};
using value_none = std::shared_ptr<value_none_t>;

struct value_undefined_t : public value_t {
    static constexpr auto kind_id = value_kind::UNDEFINED;
    std::string hint; // for debugging, to indicate where undefined came from
    value_undefined_t(const std::string & h = "") : value_t(kind_id), hint(h) {}
    virtual std::string type() const override { return hint.empty() ? "Undefined" : "Undefined (hint: '" + hint + "')"; }
    virtual bool is_undefined() const override { return true; }
    virtual bool is_hashable() const override { return true; }   // Undefined.__hash__ is id(type(self)): a dict key, equal to every other Undefined
    virtual bool as_bool() const override { return false; }
    virtual std::string as_repr() const override { return type(); }
    virtual const func_builtins & get_builtins() const override;
    virtual hasher unique_hash() const noexcept override {
        return hasher(typeid(*this));
    }
protected:
    virtual bool equivalent(const value_t & other) const override {
        return is_undefined() == other.is_undefined();
    }
};
using value_undefined = std::shared_ptr<value_undefined_t>;

//
// function type
//

struct func_args {
public:
    std::string func_name; // for error messages
    context & ctx;
    func_args(context & ctx) : ctx(ctx) {}
    value get_kwarg(const std::string & key, value default_val) const;
    value get_kwarg_or_pos(const std::string & key, size_t pos) const;
    value get_pos(size_t pos) const;
    value get_pos(size_t pos, value default_val) const;
    const std::vector<value> & get_args() const;
    size_t count() const { return args.size(); }
    void push_back(const value & val);
    void push_front(const value & val);
    void ensure_kwargs(std::initializer_list<const char *> names = {}) const;
    void ensure_count(size_t min, size_t max = 999) const {
        size_t n = args.size();
        if (n < min || n > max) {
            throw std::runtime_error("Function '" + func_name + "' expected between " + std::to_string(min) + " and " + std::to_string(max) + " arguments, got " + std::to_string(n));
        }
    }
    template<typename T> void ensure_val(const value & ptr) const {
        if (!is_val<T>(ptr)) {
            throw std::runtime_error("Function '" + func_name + "' expected value of type " + std::string(typeid(T).name()) + ", got " + ptr->type());
        }
    }
    void ensure_count(bool require0, bool require1, bool require2, bool require3) const {
        static auto bool_to_int = [](bool b) { return b ? 1 : 0; };
        size_t required = bool_to_int(require0) + bool_to_int(require1) + bool_to_int(require2) + bool_to_int(require3);
        ensure_count(required);
    }
    template<typename T0> void ensure_vals(bool required0 = true) const {
        ensure_count(required0, false, false, false);
        if (required0 && args.size() > 0) ensure_val<T0>(args[0]);
    }
    template<typename T0, typename T1> void ensure_vals(bool required0 = true, bool required1 = true) const {
        ensure_count(required0, required1, false, false);
        if (required0 && args.size() > 0) ensure_val<T0>(args[0]);
        if (required1 && args.size() > 1) ensure_val<T1>(args[1]);
    }
    template<typename T0, typename T1, typename T2> void ensure_vals(bool required0 = true, bool required1 = true, bool required2 = true) const {
        ensure_count(required0, required1, required2, false);
        if (required0 && args.size() > 0) ensure_val<T0>(args[0]);
        if (required1 && args.size() > 1) ensure_val<T1>(args[1]);
        if (required2 && args.size() > 2) ensure_val<T2>(args[2]);
    }
    template<typename T0, typename T1, typename T2, typename T3> void ensure_vals(bool required0 = true, bool required1 = true, bool required2 = true, bool required3 = true) const {
        ensure_count(required0, required1, required2, required3);
        if (required0 && args.size() > 0) ensure_val<T0>(args[0]);
        if (required1 && args.size() > 1) ensure_val<T1>(args[1]);
        if (required2 && args.size() > 2) ensure_val<T2>(args[2]);
        if (required3 && args.size() > 3) ensure_val<T3>(args[3]);
    }
private:
    std::vector<value> args;
};

struct value_func_t : public value_t {
    static constexpr auto kind_id = value_kind::FUNCTION;
    func_handler val_func;
    std::string name;
    value arg0; // bound "this" argument, if any
    // set for a macro (and a call block's caller): Jinja2's Macro object, which prints as <Macro 'name'> and has attributes
    bool is_class = false;   // a class object (`l.__class__`, `namespace`, `range`): prints as <class 'list'>
    bool is_macro = false, macro_catch_kwargs = false, macro_catch_varargs = false, macro_caller = false;
    std::vector<std::string> macro_args;
    value_func_t(const std::string & name, const func_handler & func) : value_t(kind_id), name(name) {
        val_func = func;
    }
    value_func_t(const std::string & name, const func_handler & func, const value & arg_this) : value_t(kind_id), name(name), arg0(arg_this) {
        val_func = func;
    }
    bool class_like() const { return is_class || (!arg0 && !is_macro && (name == "range" || name == "namespace" || name == "dict")); }
    virtual value invoke(const func_args & args) const override {
        func_args new_args(args); // copy
        new_args.func_name = name;
        if (arg0) {
            new_args.push_front(arg0);
        }
        return val_func(new_args);
    }
    virtual std::string type() const override { return "Function"; }
    virtual std::string as_repr() const override {
        if (is_macro) return name.empty() ? std::string("<Macro anonymous>") : "<Macro '" + name + "'>";
        if (class_like()) {
            return std::string("<class '") + (name == "namespace" ? "jinja2.utils.Namespace" : name) + "'>";
        }
        return type() + "<" + name + ">(" + (arg0 ? arg0->as_repr() : "") + ")";
    }
    virtual bool is_hashable() const override { return false; }
    virtual bool as_bool() const override { return true; }   // a macro or caller is true (`{% if caller %}`)
    virtual hasher unique_hash() const noexcept override {
        // Note: this is unused for now, we don't support function as object keys
        // use function pointer as unique identifier
        const auto target = val_func.target<func_hptr>();
        return hasher(typeid(*this)).update(&target, sizeof(target));
    }
protected:
    virtual bool equivalent(const value_t & other) const override {
        // Note: this is unused for now, we don't support function as object keys
        // compare function pointers
        // (val_func == other.val_func does not work as std::function::operator== is only used for nullptr check)
        if (kind != other.kind) {
            return false;
        }
        if (this == &other) return true;
        const auto & of = static_cast<const value_func_t &>(other);
        if (class_like() || of.class_like()) return class_like() && of.class_like() && name == of.name;   // `l.__class__ == [].__class__`
        const auto target_this  = this->val_func.target<func_hptr>();
        const auto target_other = static_cast<const value_func_t &>(other).val_func.target<func_hptr>();
        return target_this == target_other;
    }
};
using value_func = std::shared_ptr<value_func_t>;

// special value for kwarg
struct value_kwarg_t : public value_t {
    static constexpr auto kind_id = value_kind::KEYWORD;
    std::string key;
    value val;
    value_kwarg_t(const std::string & k, const value & v) : value_t(kind_id), key(k), val(v) {}
    virtual std::string type() const override { return "KwArg"; }
    virtual std::string as_repr() const override { return type(); }
    virtual bool is_hashable() const override { return true; }
    virtual hasher unique_hash() const noexcept override {
        const auto type_hash = typeid(*this).hash_code();
        auto hash = val->unique_hash();
        hash.update(&type_hash, sizeof(type_hash))
            .update(key.data(), key.size());
        return hash;
    }
protected:
    virtual bool equivalent(const value_t & other) const override {
        const value_kwarg_t & other_val = static_cast<const value_kwarg_t &>(other);
        return kind == other.kind && key == other_val.key && val == other_val.val;
    }
};
using value_kwarg = std::shared_ptr<value_kwarg_t>;


} // namespace jinja
