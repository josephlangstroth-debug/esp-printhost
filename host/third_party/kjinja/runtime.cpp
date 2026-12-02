#include "lexer.h"
#include "runtime.h"
#include "pyfmt.h"
#include "pymethods.h"
#include "value.h"
#include "utils.h"

#include <algorithm>
#include <functional>
#include <exception>
#include <string>
#include <vector>
#include <memory>
#include <cmath>

#define FILENAME "jinja-runtime"

bool g_jinja_debug = false;

namespace jinja {

void enable_debug(bool enable) {
    g_jinja_debug = enable;
}

static value_string exec_statements(const statements & stmts, context & ctx) {
    auto result = mk_val<value_array>();
    for (const auto & stmt : stmts) {
        JJ_DEBUG("Executing statement of type %s", stmt->type().c_str());
        result->push_back(output_value(exec_output_stmt(stmt, ctx)));
    }
    // convert to string parts
    value_string str = mk_val<value_string>();
    gather_string_parts_recursive(result, str);
    return str;
}

static std::string get_line_col(const std::string & source, size_t pos) {
    size_t line = 1;
    size_t col = 1;
    for (size_t i = 0; i < pos && i < source.size(); i++) {
        if (source[i] == '\n') {
            line++;
            col = 1;
        } else {
            col++;
        }
    }
    return "line " + std::to_string(line) + ", column " + std::to_string(col);
}

// execute with error handling
namespace {
struct depth_guard {
    exec_limits * lim;
    explicit depth_guard(exec_limits * l) : lim(l) {}
    ~depth_guard() { if (lim) lim->depth--; }
};
}

value statement::execute(context & ctx) const {
    std::exception_ptr pending;
    std::string message;
    exec_limits * lim = ctx.limits;
    depth_guard guard(lim);
    try {
        if (lim) {
            lim->steps++;
            lim->depth++;
            if (lim->depth > lim->max_depth_seen) lim->max_depth_seen = lim->depth;
            if (lim->max_steps && lim->steps > lim->max_steps) {
                lim->tripped = exec_limits::Steps;
                throw std::runtime_error("template step limit exceeded");
            }
            if (lim->max_depth && lim->depth > lim->max_depth) {
                lim->tripped = exec_limits::Depth;
                throw std::runtime_error("template depth limit exceeded");
            }
            if ((lim->steps & 255) == 0 && lim->should_abort && lim->should_abort()) {
                lim->tripped = exec_limits::Abort;
                throw std::runtime_error("template render aborted");
            }
        }
        return execute_impl(ctx);
    } catch (const continue_statement::signal & /* ex */) {
        pending = std::current_exception();
    } catch (const break_statement::signal & /* ex */) {
        pending = std::current_exception();
    } catch (const rethrown_exception & /* ex */) {
        pending = std::current_exception();
    } catch (const not_implemented_exception & /* ex */) {
        pending = std::current_exception();
    } catch (const std::exception & e) {
        const std::string & source = *ctx.src;
        if (source.empty()) {
            std::ostringstream oss;
            oss << "\nError executing " << type() << " at position " << pos << ": " << e.what();
            message = oss.str();
        } else {
            std::ostringstream oss;
            oss << "\n------------\n";
            oss << "While executing " << type() << " at " << get_line_col(source, pos) << " in source:\n";
            oss << peak_source(source, pos) << "\n";
            oss << "Error: " << e.what();
            message = oss.str();
        }
    }
    // throw outside the catch: MSVC keeps the unwound frames on the stack while a catch block runs
    if (pending) {
        std::rethrow_exception(pending);
    }
    // throw as another exception to avoid repeated formatting
    throw rethrown_exception(message);
}

value identifier::execute_impl(context & ctx) const {
    auto it = ctx.find_val(key);
    if (it && !it->is_undefined()) {
        if (ctx.is_get_stats) {
            value_t::stats_t::mark_used(it);
        }
        JJ_DEBUG("Identifier '%s' found, type = %s", val.c_str(), it->type().c_str());
        return it;
    }
    const auto & builtins = global_builtins();
    auto builtin = builtins.find(val);
    // the table also holds the llama.cpp chat-template globals (raise_exception, strftime_now, tojson: Jinja2 2.11 has tojson as a
    // filter only) and the tests as `test_is_NAME` entries; none of them is a name a template can read (Klipper's globals are range,
    // dict, lipsum, cycler, joiner and namespace)
    const bool hidden = val == "raise_exception" || val == "strftime_now" || val == "tojson" || val.compare(0, 8, "test_is_") == 0;
    if (builtin != builtins.end() && !hidden) {
        JJ_DEBUG("Identifier '%s' found in builtins", val.c_str());
        return mk_val<value_func>(val, builtin->second);
    }
    JJ_DEBUG("Identifier '%s' not found, returning undefined", val.c_str());
    return mk_val<value_undefined>(val);
}

value object_literal::execute_impl(context & ctx) const {
    auto obj = mk_val<value_object>();
    for (const auto & pair : val) {
        value key = pair.first->execute(ctx);
        value val = pair.second->execute(ctx);
        JJ_DEBUG("Object literal: setting key '%s' with value type %s", key->as_string().str().c_str(), val->type().c_str());
        obj->insert(key, val);
    }
    return obj;
}

static value exec_binary_op(context & ctx, const token & op, value left_val, value right_val);

value py_binary_op(context & ctx, const std::string & op, const value & a, const value & b) {   // for the dunder methods (l.__add__(x))
    const token t{token::additive_binary_operator, op, 0};
    return exec_binary_op(ctx, t, a, b);
}

static value exec_binary_op(context & ctx, const token & op, value left_val, value right_val) {
    // Equality operators
    JJ_DEBUG("Executing binary expression %s '%s' %s", left_val->type().c_str(), op.value.c_str(), right_val->type().c_str());
    if (op.value == "==") {
        return mk_val<value_bool>(py_equal(left_val, right_val));
    } else if (op.value == "!=") {
        return mk_val<value_bool>(!py_equal(left_val, right_val));
    }

    // `~` is str(left) + str(right) for any operands (an Undefined prints as empty, None as None, a list as its repr)
    if (op.value == "~") {
        auto to_jstring = [](const value & v) -> string {
            return is_val<value_string>(v) ? v->as_string() : string(value_to_py_str(v));
        };
        auto res = mk_val<value_string>();
        res->val_str = to_jstring(left_val).append(to_jstring(right_val));
        return res;
    }

    auto test_is_in = [&]() -> bool {
        func_args args(ctx);
        args.push_back(left_val);
        args.push_back(right_val);
        return global_builtins().at("test_is_in")(args)->as_bool();
    };

    // `name in printer`: GetStatusWrapper.__contains__ (str(name).strip() is a status object)
    if ((op.value == "in" || op.value == "not in") && is_val<value_object>(right_val) && cast_val<value_object>(right_val)->is_status) {
        const bool member = py_status_get(right_val, left_val) != nullptr;
        return mk_val<value_bool>(op.value == "in" ? member : !member);
    }

    // str % value: printf-style formatting, whatever the right operand is (None and Undefined included)
    if (op.value == "%" && is_val<value_string>(left_val)) {
        return mk_val<value_string>(py_percent_format(left_val->as_string().str(), right_val));
    }

    // generators (one pass: `x in g` takes the items up to the match) and dict views (no + or *)
    {
        const bool in_op = op.value == "in" || op.value == "not in";
        if (in_op && array_seq(right_val) == value_array_t::SEQ_GENERATOR) {
            auto * g = static_cast<value_array_t *>(right_val.get());
            size_t n = 0;
            bool member = false;
            g->as_array();   // runs a pending generator
            while (n < g->val_arr.size() && !member) { member = py_equal_elem(left_val, g->val_arr[n]); n++; }
            g->val_arr.erase(g->val_arr.begin(), g->val_arr.begin() + static_cast<std::ptrdiff_t>(n));
            return mk_val<value_bool>(op.value == "in" ? member : !member);
        }
        const auto lseq = array_seq(left_val), rseq = array_seq(right_val);
        const bool lodd = lseq != value_array_t::SEQ_LIST;   // generator, dict view, range: none of them adds or repeats
        const bool rodd = rseq != value_array_t::SEQ_LIST;
        if ((lodd || rodd) && (op.value == "+" || op.value == "*")) {
            throw std::runtime_error("TypeError: unsupported operand type(s) for " + op.value + ": '" + py_type_name(left_val) + "' and '" + py_type_name(right_val) + "'");
        }
    }

    // Handle undefined and null values
    if (is_val<value_undefined>(left_val) || is_val<value_undefined>(right_val)) {
        if (is_val<value_undefined>(right_val) && (op.value == "in" || op.value == "not in")) {
            // Special case: `anything in undefined` is `false` and `anything not in undefined` is `true`
            return mk_val<value_bool>(op.value == "not in");
        }
        if (is_val<value_undefined>(left_val) && (op.value == "in" || op.value == "not in") &&
                (is_val<value_array>(right_val) || is_val<value_object>(right_val))) {
            // an Undefined compares equal to nothing but another Undefined: `missing in [1]` is False
            bool member = false;
            if (is_val<value_array>(right_val)) {
                for (const auto & item : right_val->as_array()) member = member || item->is_undefined();
            } else {
                member = right_val->has_key(left_val);   // Undefined is a valid dict key (every Undefined hashes and compares alike)
            }
            return mk_val<value_bool>(op.value == "in" ? member : !member);
        }
        throw std::runtime_error("UndefinedError: cannot perform operation " + op.value + " on an undefined value");
    } else if (is_val<value_none>(left_val) || is_val<value_none>(right_val)) {
        if (!is_val<value_none>(right_val) && (op.value == "in" || op.value == "not in")) {
            // case: none in {'low': 1}
            // A null left operand is looked up like any other value.
            bool member = test_is_in();
            return mk_val<value_bool>(op.value == "in" ? member : !member);
        }
        throw std::runtime_error("TypeError: unsupported operand type(s) for " + op.value + ": '" + py_type_name(left_val) + "' and '" + py_type_name(right_val) + "'");
    }

    // Number operations (bool is an int, as in Python); ints are exact 64-bit, an overflow is an error
    auto is_i = [](const value & v) { return is_val<value_int>(v) || is_val<value_bool>(v); };
    auto is_num = [&](const value & v) { return is_i(v) || is_val<value_float>(v); };
    if (is_num(left_val) && is_num(right_val)) {
        const bool ints = is_i(left_val) && is_i(right_val);
        const std::string & o = op.value;
        if (o == "+" || o == "-" || o == "*") {
            if (ints) {
                const int64_t x = left_val->as_int(), y = right_val->as_int();
                int64_t r;
                const bool overflow = o == "+" ? __builtin_add_overflow(x, y, &r) : o == "-" ? __builtin_sub_overflow(x, y, &r) : __builtin_mul_overflow(x, y, &r);
                if (overflow) {
                    throw std::runtime_error("OverflowError: integer overflow (kjinja integers are 64-bit)");
                }
                return mk_val<value_int>(r);
            }
            const double a = left_val->as_float(), b = right_val->as_float();
            return mk_val<value_float>(o == "+" ? a + b : o == "-" ? a - b : a * b);
        } else if (o == "/") {
            return py_num_truediv(left_val, right_val);
        } else if (o == "//") {
            return py_num_floordiv(left_val, right_val);
        } else if (o == "%") {
            return py_num_mod(left_val, right_val);
        } else if (o == "**") {
            return py_num_pow(left_val, right_val);
        } else if (o == "<" || o == ">" || o == ">=" || o == "<=") {
            bool r;
            if (ints) {
                const int64_t x = left_val->as_int(), y = right_val->as_int();
                r = o == "<" ? x < y : o == ">" ? x > y : o == ">=" ? x >= y : x <= y;
            } else {
                const int c = py_num_cmp(left_val, right_val);   // exact for an int against a float; 2 is nan, every ordering false
                r = c == 2 ? false : o == "<" ? c < 0 : o == ">" ? c > 0 : o == ">=" ? c >= 0 : c <= 0;
            }
            return mk_val<value_bool>(r);
        }
    }

    // Array operations
    if (is_val<value_array>(left_val) && is_val<value_array>(right_val)) {
        if (op.value == "+") {
            // list + list is a list, tuple + tuple a tuple; Python does not mix them
            if (left_val->kind != right_val->kind) {
                throw std::runtime_error("TypeError: can only concatenate " + std::string(left_val->kind == value_kind::TUPLE ? "tuple" : "list") +
                                         " to " + (left_val->kind == value_kind::TUPLE ? "tuple" : "list"));
            }
            std::vector<value> items = left_val->as_array();
            const auto & right_arr = right_val->as_array();
            items.insert(items.end(), right_arr.begin(), right_arr.end());
            if (left_val->kind == value_kind::TUPLE) {
                return mk_val<value_tuple>(std::move(items));
            }
            return mk_val<value_array>(std::move(items));
        }
        if (op.value == "in" || op.value == "not in") {
            // case: [1, 2] in [[1, 2]]
            const bool member = test_is_in();
            return mk_val<value_bool>(op.value == "in" ? member : !member);
        }
    } else if (is_val<value_array>(right_val)) {
        // case: 1 in [0, 1, 2]
        bool member = test_is_in();
        if (op.value == "in") {
            return mk_val<value_bool>(member);
        } else if (op.value == "not in") {
            return mk_val<value_bool>(!member);
        }
    }

    // String concatenation with + (two strings; Python does not add a string and a number)
    if (is_val<value_string>(left_val) && is_val<value_string>(right_val) && op.value == "+") {
        JJ_DEBUG("String concatenation with %s operator", op.value.c_str());
        auto output = left_val->as_string().append(right_val->as_string());
        auto res = mk_val<value_string>();
        res->val_str = std::move(output);
        return res;
    }

    // Python-style repetition of a str, list or tuple by an int (a bool is an int; a count below 1 gives an empty one)
    if (op.value == "*" && is_i(left_val) != is_i(right_val) && (is_val<value_string>(left_val) || is_val<value_string>(right_val) ||
                                                               is_val<value_array>(left_val) || is_val<value_array>(right_val))) {
        const value & seq = is_i(left_val) ? right_val : left_val;
        const int64_t repeat = is_i(left_val) ? left_val->as_int() : right_val->as_int();
        if (is_val<value_string>(seq)) {
            auto res = mk_val<value_string>();
            if (repeat > 0 && seq->as_string().str().size() * static_cast<uint64_t>(repeat) > 100000000ULL) {
                throw std::runtime_error("MemoryError: the repeated string is too large (kjinja stops at 100 MB)");
            }
            if (seq->as_string().str().empty()) return res;   // '' * 2**40 is '' and must not loop (or allocate) 2**40 times
            for (int64_t i = 0; i < repeat; ++i) res->val_str.append(seq->as_string());
            return res;
        }
        std::vector<value> items;
        if (repeat > 0 && seq->as_array().size() * static_cast<uint64_t>(repeat) > 100000000ULL) {
            throw std::runtime_error("MemoryError: the repeated sequence is too large");
        }
        if (seq->as_array().empty()) return is_val<value_tuple>(seq) ? value(mk_val<value_tuple>(std::move(items))) : value(mk_val<value_array>(std::move(items)));
        for (int64_t i = 0; i < repeat; ++i) items.insert(items.end(), seq->as_array().begin(), seq->as_array().end());
        if (is_val<value_tuple>(seq)) return mk_val<value_tuple>(std::move(items));
        return mk_val<value_array>(std::move(items));
    }

    // String membership
    if (is_val<value_string>(left_val) && is_val<value_string>(right_val)) {
        // case: "a" in "abc"
        if (op.value == "in" || op.value == "not in") {
            bool member = test_is_in();
            return mk_val<value_bool>(op.value == "in" ? member : !member);
        }
        // case: "a" < "b"; UTF-8 byte order is the same as codepoint order, like python
        const std::string a = left_val->as_string().str();
        const std::string b = right_val->as_string().str();
        if (op.value == "<")  { return mk_val<value_bool>(a <  b); }
        if (op.value == ">")  { return mk_val<value_bool>(a >  b); }
        if (op.value == "<=") { return mk_val<value_bool>(a <= b); }
        if (op.value == ">=") { return mk_val<value_bool>(a >= b); }
    }

    // Value key in object
    if (is_val<value_object>(right_val) && cast_val<value_object>(right_val)->is_namespace && (op.value == "in" || op.value == "not in")) {
        throw std::runtime_error("TypeError: argument of type 'Namespace' is not iterable");
    }
    if (is_val<value_object>(right_val)) {
        // case: key in {key: value}
        bool member = test_is_in();
        if (op.value == "in") {
            return mk_val<value_bool>(member);
        } else if (op.value == "not in") {
            return mk_val<value_bool>(!member);
        }
    }

    // dict_keys and dict_items views are set-like: < <= > >= are the (proper) subset and superset tests, not an order
    if ((op.value == "<" || op.value == ">" || op.value == "<=" || op.value == ">=") && array_seq(left_val) == value_array_t::SEQ_DICT_VIEW &&
        array_seq(right_val) == value_array_t::SEQ_DICT_VIEW && cast_val<value_array>(left_val)->aux[0] != 1 && cast_val<value_array>(right_val)->aux[0] != 1) {
        const auto & x = left_val->as_array();
        const auto & y = right_val->as_array();
        auto subset = [](const std::vector<value> & p, const std::vector<value> & q) {
            for (const auto & e : p) { bool f = false; for (const auto & g : q) if (py_equal_elem(e, g)) { f = true; break; } if (!f) return false; }
            return true;
        };
        if (op.value == "<") return mk_val<value_bool>(x.size() < y.size() && subset(x, y));
        if (op.value == "<=") return mk_val<value_bool>(x.size() <= y.size() && subset(x, y));
        if (op.value == ">") return mk_val<value_bool>(x.size() > y.size() && subset(y, x));
        return mk_val<value_bool>(x.size() >= y.size() && subset(y, x));
    }

    // ordering of lists and tuples (element by element), and the TypeError of every other mix (a number and a str, ...)
    if (op.value == "<" || op.value == ">" || op.value == "<=" || op.value == ">=") {
        const bool lt = op.value == "<" || op.value == ">=";   // a < b, or its negation
        const int c = lt ? py_compare(left_val, right_val) : py_compare(right_val, left_val);   // a > b is b < a
        const bool less = c < 0;
        return mk_val<value_bool>(op.value == "<" || op.value == ">" ? less : !less);
    }

    throw std::runtime_error("TypeError: unsupported operand type(s) for " + op.value + ": '" + py_type_name(left_val) + "' and '" + py_type_name(right_val) + "'");
}

// Would Jinja2's optimizer fold this expression to a literal at compile time? (nodes.Expr.as_const: literals, unary and binary
// operators, comparisons, conditional expressions, tests and every filter except the context filters; a name, a call
// or a printer value never folds.) Only used to reproduce the "(-2) ** n" quirk in binary_expression::execute_impl.
// the value a constant sub-expression has when Jinja2 folds it (a failing subscript of constants is an Undefined there, see
// member_expression::execute_impl); null when it cannot be folded (Jinja2: Impossible)
static value kj_fold_value(const statement * st, context & ctx);
static bool kj_is_const_expr(const statement * st, context & ctx) {
    if (!st) return false;
    if (dynamic_cast<const integer_literal *>(st) || dynamic_cast<const float_literal *>(st) || dynamic_cast<const string_literal *>(st)) return true;
    if (auto id = dynamic_cast<const identifier *>(st)) {
        const std::string & n = id->val;
        return n == "true" || n == "false" || n == "none" || n == "True" || n == "False" || n == "None";
    }
    if (auto u = dynamic_cast<const unary_expression *>(st)) return kj_is_const_expr(u->argument.get(), ctx);
    if (auto b = dynamic_cast<const binary_expression *>(st)) {
        if (!kj_is_const_expr(b->left.get(), ctx)) return false;
        if (b->op.value == "and" || b->op.value == "or") {   // Python's short circuit: the right side is only asked when it is needed
            value lval = kj_fold_value(b->left.get(), ctx);
            if (!lval) return false;
            const bool lv = lval->as_bool();
            if (b->op.value == "and" ? !lv : lv) return true;
        }
        return kj_is_const_expr(b->right.get(), ctx);
    }
    if (auto t = dynamic_cast<const ternary_expression *>(st)) {   // CondExpr.as_const: the test and the branch it picks
        if (!kj_is_const_expr(t->condition.get(), ctx)) return false;
        value cval = kj_fold_value(t->condition.get(), ctx);
        if (!cval) return false;
        return cval->as_bool() ? kj_is_const_expr(t->true_expr.get(), ctx) : kj_is_const_expr(t->false_expr.get(), ctx);
    }
    if (auto m = dynamic_cast<const member_expression *>(st)) {   // Getitem / Getattr.as_const on constants (a slice bound too)
        if (!kj_is_const_expr(m->object.get(), ctx)) return false;
        if (!m->computed) return true;
        if (auto sl = dynamic_cast<const slice_expression *>(m->property.get())) {
            return (!sl->start_expr || kj_is_const_expr(sl->start_expr.get(), ctx)) && (!sl->stop_expr || kj_is_const_expr(sl->stop_expr.get(), ctx)) &&
                   (!sl->step_expr || kj_is_const_expr(sl->step_expr.get(), ctx));
        }
        return kj_is_const_expr(m->property.get(), ctx);
    }
    if (auto o = dynamic_cast<const object_literal *>(st)) {
        for (const auto & kv : o->val) if (!kj_is_const_expr(kv.first.get(), ctx) || !kj_is_const_expr(kv.second.get(), ctx)) return false;
        return true;
    }
    if (auto a = dynamic_cast<const array_literal *>(st)) { for (const auto & i : a->val) if (!kj_is_const_expr(i.get(), ctx)) return false; return true; }
    if (auto a = dynamic_cast<const tuple_literal *>(st)) { for (const auto & i : a->val) if (!kj_is_const_expr(i.get(), ctx)) return false; return true; }
    if (auto f = dynamic_cast<const filter_expression *>(st)) {
        if (!kj_is_const_expr(f->operand.get(), ctx)) return false;
        const statement * fs = f->filter.get();
        const identifier * name = dynamic_cast<const identifier *>(fs);
        const statements * args = nullptr;
        if (auto c = dynamic_cast<const call_expression *>(fs)) { name = dynamic_cast<const identifier *>(c->callee.get()); args = &c->args; }
        if (!name) return false;
        static const char * const ctxfilters[] = {"map", "select", "reject", "selectattr", "rejectattr", "random"};
        for (const char * n : ctxfilters) if (name->val == n) return false;
        if (args) for (const auto & a : *args) {
            const statement * as = a.get();
            if (auto k = dynamic_cast<const keyword_argument_expression *>(as)) as = k->val.get();
            if (!kj_is_const_expr(as, ctx)) return false;
        }
        return true;   // (Jinja2: a filter that raises on its constants is Impossible, but the one place that asks, `**`, has evaluated both operands already)
    }
    if (auto t = dynamic_cast<const test_expression *>(st)) {   // Test.as_const: folds like a filter (the `not` of "is not" folds with it)
        if (!kj_is_const_expr(t->operand.get(), ctx)) return false;
        if (auto c = dynamic_cast<const call_expression *>(t->test.get())) {
            for (const auto & a : c->args) {
                const statement * as = a.get();
                if (auto k = dynamic_cast<const keyword_argument_expression *>(as)) as = k->val.get();
                if (!kj_is_const_expr(as, ctx)) return false;
            }
        }
        return true;
    }
    return false;
}

static value kj_fold_value(const statement * st, context & ctx) {
    struct restore { context & c; const statement * saved; ~restore() { c.output_root = saved; } } guard{ctx, ctx.output_root};
    ctx.output_root = st;   // the sub-expression is folded as a whole of its own
    try {
        return st->execute(ctx);
    } catch (const std::runtime_error &) {
        return nullptr;
    }
}

value binary_expression::execute_impl(context & ctx) const {
    value left_val = left->execute(ctx);

    // Logical operators
    if (op.value == "and") {
        JJ_DEBUG("Executing logical test: %s AND %s", left->type().c_str(), right->type().c_str());
        return left_val->as_bool() ? right->execute(ctx) : std::move(left_val);
    } else if (op.value == "or") {
        JJ_DEBUG("Executing logical test: %s OR %s", left->type().c_str(), right->type().c_str());
        return left_val->as_bool() ? std::move(left_val) : right->execute(ctx);
    }

    if (op.value == "**" && (is_val<value_int>(left_val) || is_val<value_float>(left_val))) {
        // Jinja2 2.11 folds a constant expression to a literal and writes a negative one WITHOUT parentheses into the
        // generated Python, so with a base that folds to a negative number and an exponent that is not constant,
        // `(-2) ** n` is computed as -(2 ** n): (-1) ** 4 is -1 and (-2) ** 2 is -4 on Klipper
        value right_val = right->execute(ctx);
        const bool neg = is_val<value_int>(left_val) ? left_val->as_int() < 0
                       : (std::signbit(left_val->as_float()) && std::isfinite(left_val->as_float()));
        if (neg && kj_is_const_expr(left.get(), ctx) && !kj_is_const_expr(right.get(), ctx)) {
            value pos = is_val<value_int>(left_val) ? value(mk_val<value_int>(-left_val->as_int())) : value(mk_val<value_float>(-left_val->as_float()));
            value r = exec_binary_op(ctx, op, std::move(pos), std::move(right_val));
            if (is_val<value_int>(r)) {
                if (r->as_int() == INT64_MIN) throw std::runtime_error("OverflowError: integer overflow (kjinja integers are 64-bit)");
                return mk_val<value_int>(-r->as_int());
            }
            return mk_val<value_float>(-r->as_float());
        }
        return exec_binary_op(ctx, op, std::move(left_val), std::move(right_val));
    }
    value r = exec_binary_op(ctx, op, std::move(left_val), right->execute(ctx));
    if (op.value == "*" && (is_val<value_array>(r)) && kj_is_const_expr(this, ctx)) {
        // Jinja2 folds `[[0]] * 3` to a constant and writes it into the Python source as three separate lists: no aliasing
        std::function<value(const value &)> detach = [&](const value & v) -> value {
            if (is_val<value_array>(v) && array_seq(v) == value_array_t::SEQ_LIST) {
                std::vector<value> items;
                for (const auto & i : v->as_array()) items.push_back(detach(i));
                return is_val<value_tuple>(v) ? value(mk_val<value_tuple>(std::move(items))) : value(mk_val<value_array>(std::move(items)));
            }
            if (is_val<value_object>(v) && !cast_val<value_object>(v)->is_namespace) {
                auto o = mk_val<value_object>();
                for (const auto & kv : v->as_ordered_object()) o->insert(kv.first, detach(kv.second));
                return o;
            }
            return v;
        };
        return detach(r);
    }
    return r;
}

value comparison_chain_expression::execute_impl(context & ctx) const {
    value left_val = operands[0]->execute(ctx);
    value res;
    for (size_t i = 0; i < ops.size(); ++i) {
        value right_val = operands[i + 1]->execute(ctx);
        res = exec_binary_op(ctx, ops[i], left_val, right_val);
        if (!res->as_bool()) {
            break; // same as "and", the next operands are not executed
        }
        left_val = std::move(right_val);
    }
    return res;
}

static void exec_call_args(context & ctx, const statements & arg_stmts, func_args & args) {
    for (const auto & arg_stmt : arg_stmts) {
        if (!is_stmt<spread_expression>(arg_stmt)) {
            auto arg_val = arg_stmt->execute(ctx);
            JJ_DEBUG("  Argument type: %s", arg_val->type().c_str());
            args.push_back(arg_val);
            continue;
        }
        auto spread = cast_stmt<spread_expression>(arg_stmt);
        value val = spread->argument->execute(ctx);
        JJ_DEBUG("  Unpacked argument type: %s", val->type().c_str());
        if (spread->is_kwargs) {
            if (!is_val<value_object>(val)) {
                throw std::runtime_error("Argument after ** must be an object, got " + val->type());
            }
            for (const auto & pair : val->as_ordered_object()) {
                if (!is_val<value_string>(pair.first)) {
                    throw std::runtime_error("Keyword argument key must be a string, got " + pair.first->type());
                }
                for (const auto & prev : args.get_args()) {
                    if (const auto * pk = cast_val<value_kwarg>(prev); pk && pk->key == pair.first->as_string().str())
                        throw std::runtime_error("TypeError: got multiple values for keyword argument '" + pk->key + "'");
                }
                args.push_back(mk_val<value_kwarg>(pair.first->as_string().str(), pair.second));
            }
        } else {
            if (!is_val<value_array>(val) && !is_val<value_string>(val) && !is_val<value_object>(val) && !val->is_undefined()) {   // an Undefined unpacks to no arguments
                throw std::runtime_error("TypeError: argument after * must be an iterable, not " + py_type_name(val));
            }
            for (const auto & item : py_iterate(val)) {   // a list, a str's characters, a dict's keys, a generator's items
                args.push_back(item);
            }
        }
    }
}

static value apply_filter(context & ctx, const statement_ptr & filter, value input) {
    JJ_DEBUG("Applying filter to %s", input->type().c_str());

    if (is_stmt<identifier>(filter)) {
        auto filter_id = cast_stmt<identifier>(filter)->val;
        JJ_DEBUG("Applying filter '%s' to %s", filter_id.c_str(), input->type().c_str());
        return apply_filter_by_name(ctx, filter_id, input, func_args(ctx));

    } else if (is_stmt<call_expression>(filter)) {
        auto call = cast_stmt<call_expression>(filter);
        if (!is_stmt<identifier>(call->callee)) {
            throw std::runtime_error("Filter callee must be an identifier");
        }
        auto filter_id = cast_stmt<identifier>(call->callee)->val;

        JJ_DEBUG("Applying filter '%s' with arguments to %s", filter_id.c_str(), input->type().c_str());
        func_args args(ctx);
        exec_call_args(ctx, call->args, args);

        return apply_filter_by_name(ctx, filter_id, input, args);

    } else {
        throw std::runtime_error("Invalid filter expression");
    }
}

value filter_expression::execute_impl(context & ctx) const {
    return apply_filter(ctx, filter, operand->execute(ctx));
}

value filter_statement::execute_impl(context & ctx) const {
    // eval body as string, then apply filter
    context inner(ctx);   // a filter block is a scope of its own
    value result;
    if (body.size() == 1 && is_stmt<filter_statement>(body[0]) && cast_stmt<filter_statement>(body[0])->chained) {
        result = apply_filter(ctx, filter, body[0]->execute(inner));   // {% filter a|b %}: b gets what a returned, not its text
    } else {
        auto body_val = exec_statements(body, inner);
        value_string parts = mk_val<value_string>();
        gather_string_parts_recursive(body_val, parts);
        JJ_DEBUG("FilterStatement: applying filter to body string of length %zu", parts->val_str.length());
        result = apply_filter(ctx, filter, parts);
    }
    // the block's value is yielded as it is and Klipper joins the pieces with ''.join(): a result that is not a str is a TypeError
    if (!chained && !is_val<value_string>(result)) {
        throw std::runtime_error("TypeError: sequence item 0: expected str instance, " + py_type_name(result) + " found");
    }
    return result;
}

value test_expression::execute_impl(context & ctx) const {
    // NOTE: "value is something" translates to function call "test_is_something(value)"
    const auto & builtins = global_builtins();

    std::string test_id;
    value input = operand->execute(ctx);

    func_args args(ctx);
    args.push_back(input);

    if (is_stmt<identifier>(test)) {
        test_id = cast_stmt<identifier>(test)->val;
    } else if (is_stmt<call_expression>(test)) {
        auto call = cast_stmt<call_expression>(test);
        if (!is_stmt<identifier>(call->callee)) {
            throw std::runtime_error("Test callee must be an identifier");
        }
        test_id = cast_stmt<identifier>(call->callee)->val;

        JJ_DEBUG("Applying test '%s' with arguments to %s", test_id.c_str(), input->type().c_str());
        exec_call_args(ctx, call->args, args);

    } else {
        throw std::runtime_error("Invalid test expression");
    }

    const std::string test_name = "test_is_" + test_id;
    auto it = builtins.find(test_name);
    JJ_DEBUG("Test expression %s '%s' %s (using function '%s')", operand->type().c_str(), test_id.c_str(), negate ? "(negate)" : "", test_name.c_str());
    if (it == builtins.end()) {
        throw std::runtime_error("Unknown test '" + test_id + "'");
    }

    if (ctx.is_get_stats) {
        value_t::stats_t::mark_used(input);
        input->stats.ops.insert(test_name);
    }

    auto res = it->second(bind_test_args(test_id, args));

    if (negate) {
        return mk_val<value_bool>(!res->as_bool());
    } else {
        return res;
    }
}

value unary_expression::execute_impl(context & ctx) const {
    value operand_val = argument->execute(ctx);
    JJ_DEBUG("Executing unary expression with operator '%s'", op.value.c_str());

    if (op.value == "not") {
        return mk_val<value_bool>(!operand_val->as_bool());
    }
    if ((op.value == "-" || op.value == "+") && operand_val->is_undefined()) {
        throw std::runtime_error("UndefinedError: unary " + op.value + " of an undefined value");
    }
    if (op.value == "-") {
        if (is_val<value_int>(operand_val) || is_val<value_bool>(operand_val)) {
            if (operand_val->as_int() == INT64_MIN) throw std::runtime_error("OverflowError: integer overflow (kjinja integers are 64-bit)");
            return mk_val<value_int>(-operand_val->as_int());
        } else if (is_val<value_float>(operand_val)) {
            return mk_val<value_float>(-operand_val->as_float());
        } else {
            throw std::runtime_error("TypeError: bad operand type for unary -: '" + py_type_name(operand_val) + "'");
        }
    } else if (op.value == "+") {
        if (is_val<value_int>(operand_val) || is_val<value_float>(operand_val)) {
            return operand_val;
        }
        if (is_val<value_bool>(operand_val)) return mk_val<value_int>(operand_val->as_int());
        throw std::runtime_error("TypeError: bad operand type for unary +: '" + py_type_name(operand_val) + "'");
    }

    throw std::runtime_error("Unknown unary operator '" + op.value + "'");
}

value if_statement::execute_impl(context & ctx) const {
    value test_val = test->execute(ctx);

    auto out = mk_val<value_array>();
    if (test_val->as_bool()) {
        for (auto & stmt : body) {
            JJ_DEBUG("IF --> Executing THEN body, current block: %s", stmt->type().c_str());
            out->push_back(output_value(exec_output_stmt(stmt, ctx)));
        }
    } else {
        for (auto & stmt : alternate) {
            JJ_DEBUG("IF --> Executing ELSE body, current block: %s", stmt->type().c_str());
            out->push_back(output_value(exec_output_stmt(stmt, ctx)));
        }
    }
    // convert to string parts
    value_string str = mk_val<value_string>();
    gather_string_parts_recursive(out, str);
    return str;
}

// Python's tuple unpacking `a, (b, c) = value`: the value is iterated (a list, a tuple, a str's characters, a dict's keys, a
// generator's items); the number of items must match. A target is an identifier or a tuple of targets.
static void assign_target(const statement_ptr & target, const value & v, context & ctx, const char * where) {
    if (auto * id = cast_stmt<identifier>(target)) {
        ctx.set_val(id->val, v);
        return;
    }
    auto * tuple = cast_stmt<tuple_literal>(target);
    if (!tuple) throw std::runtime_error(std::string("Cannot unpack to non-identifier") + where + ": " + target->type());
    std::vector<value> els;
    if (is_val<value_array>(v)) els = array_seq(v) == value_array_t::SEQ_GENERATOR ? py_take_all(v)->as_array() : v->as_array();
    else if (is_val<value_string>(v) || is_val<value_object>(v)) els = py_iterate(v);
    else throw std::runtime_error(std::string("TypeError: cannot unpack non-iterable ") + py_type_name(v) + " object" + where);
    if (els.size() != tuple->val.size()) {
        throw std::runtime_error(std::string("ValueError: ") + (tuple->val.size() > els.size() ? "not enough values to unpack" : "too many values to unpack") + where +
                                 " (expected " + std::to_string(tuple->val.size()) + ", got " + std::to_string(els.size()) + ")");
    }
    for (size_t i = 0; i < els.size(); ++i) assign_target(tuple->val[i], els[i], ctx, where);
}

// the value a tuple target puts together again from an item: (a, (b, c)) of [1, [2, 3]] is the tuple (1, (2, 3))
static value rebuild_target(const statement_ptr & target, const value & v) {
    auto * tuple = cast_stmt<tuple_literal>(target);
    if (!tuple) return v;
    std::vector<value> els;
    if (is_val<value_array>(v)) els = array_seq(v) == value_array_t::SEQ_GENERATOR ? py_take_all(v)->as_array() : v->as_array();
    else els = py_iterate(v);
    std::vector<value> out;
    for (size_t i = 0; i < els.size() && i < tuple->val.size(); i++) out.push_back(rebuild_target(tuple->val[i], els[i]));
    return mk_val<value_tuple>(std::move(out));
}

// The iterator a for loop runs on (Jinja2's LoopContext wraps a Python iterator): `pull` gives the next item or false, an
// exhausted iterator stays exhausted, and `after` holds the one item that loop.last, loop.nextitem or loop.length took out early
struct loop_iter {
    std::function<bool(value &)> pull;
    bool done = false;
    bool has_after = false;
    value after;
    bool raw_next(value & out) {
        if (done) return false;
        if (!pull(out)) { done = true; return false; }
        return true;
    }
    bool next(value & out) {
        if (has_after) { out = after; after = value(); has_after = false; return true; }
        return raw_next(out);
    }
    bool peek() {   // LoopContext._peek_next
        if (has_after) return true;
        value v;
        if (!raw_next(v)) return false;
        after = v;
        has_after = true;
        return true;
    }
};
struct loop_state {
    loop_iter it;
    bool alive = true;                 // false once the loop has ended (a loop object kept in a variable outlives it)
    bool sized = false;                // the iterable has a len() (a list, tuple, range, dict, view, str); a generator or a filtered loop has none
    std::function<int64_t()> size_fn;
    bool have_length = false;
    int64_t length = 0;
    int64_t index0 = -1;
};
static bool loop_peek(loop_state & st) { return st.alive ? st.it.peek() : st.it.has_after; }
// LoopContext.length: len(iterable) at its first use, or, for a generator, the rest of it taken out of the iterator
static int64_t loop_length(loop_state & st) {
    if (st.have_length) return st.length;
    if (st.sized && st.alive) {
        st.length = st.size_fn();
    } else if (st.alive) {
        auto rest = std::make_shared<std::vector<value>>();
        value v;
        while (st.it.raw_next(v)) rest->push_back(v);
        st.length = static_cast<int64_t>(rest->size()) + (st.index0 + 1) + (st.it.has_after ? 1 : 0);
        auto pos = std::make_shared<size_t>(0);
        st.it.pull = [rest, pos](value & out) -> bool {
            if (*pos >= rest->size()) return false;
            out = (*rest)[(*pos)++];
            return true;
        };
        st.it.done = false;
    } else {
        st.length = st.index0 + 1 + (st.it.has_after ? 1 : 0);
    }
    st.have_length = true;
    return st.length;
}

value for_statement::execute_impl(context & ctx) const {
    return run(ctx, nullptr, 0);
}

value for_statement::run(context & ctx, const value * iterable_override, int depth) const {
    context scope(ctx); // new scope for loop variables

    const jinja::select_expression * select_expr = cast_stmt<select_expression>(iterable);
    statement_ptr test_expr_nullptr;

    const statement_ptr & iter_expr = select_expr ? select_expr->lhs : iterable;
    const statement_ptr & test_expr = select_expr ? select_expr->test : test_expr_nullptr;

    JJ_DEBUG("Executing for statement, iterable type: %s", iter_expr->type().c_str());

    value iterable_val = iterable_override ? *iterable_override : iter_expr->execute(scope);

    // mark the variable being iterated as used for stats
    if (ctx.is_get_stats) {
        value_t::stats_t::mark_used(iterable_val);
        iterable_val->stats.ops.insert("array_access");
    }

    if (iterable_val->is_undefined()) {
        JJ_DEBUG("%s", "For loop iterable is undefined, skipping loop");
        iterable_val = mk_val<value_array>();
    }

    if (is_val<value_string>(iterable_val)) {
        iterable_val = mk_val<value_array>(py_iterate(iterable_val));   // a str iterates over its characters
    }
    if (is_val<value_object>(iterable_val) && cast_val<value_object>(iterable_val)->is_namespace) {
        throw std::runtime_error("TypeError: 'Namespace' object is not iterable");
    }
    if (is_val<value_object>(iterable_val) && cast_val<value_object>(iterable_val)->is_loop) {
        throw std::runtime_error("NotImplementedError: iterating the loop object (Jinja2 hands out the remaining (item, loop) pairs and consumes them from the loop) is not supported");
    }
    if (!is_val<value_array>(iterable_val) && !is_val<value_object>(iterable_val)) {
        throw std::runtime_error("TypeError: '" + py_type_name(iterable_val) + "' object is not iterable: expected iterable or object type in for loop: got " + iterable_val->type());
    }

    if (!is_stmt<identifier>(loopvar) && !is_stmt<tuple_literal>(loopvar)) {
        throw std::runtime_error("Invalid loop variable(s): " + loopvar->type());
    }
    // bind one item to the loop variable(s): an identifier, or a (nested) tuple target that unpacks any iterable item
    const auto bind_item = [this](context & c, const value & item) {
        if (auto * id = cast_stmt<identifier>(loopvar)) c.set_val(id->val, item);
        else assign_target(loopvar, item, c, "");
    };

    // The loop runs on a Python-style iterator, as Jinja2's LoopContext does: one item is pulled when the body is about to run,
    // an `if` filter is a generator that tests an item only when it is pulled (so it sees what the bodies before it changed),
    // a list is read live by index (an exhausted list iterator stays exhausted), a dict raises when its size changes, and
    // loop.last, loop.nextitem and loop.length take items out of the iterator early (one item of lookahead, kept for the next turn)
    struct cursor { size_t pos = 0; bool fin = false; };
    auto st = std::make_shared<loop_state>();
    const bool filtered = select_expr && test_expr;
    std::function<bool(value &)> base;
    const auto as_view = cast_val<value_array>(iterable_val);
    if (is_val<value_object>(iterable_val) || (as_view && as_view->seq == value_array_t::SEQ_DICT_VIEW && as_view->src)) {
        // a dict, or a keys(), values() or items() view of one: Python raises when the dict's size changes during the loop, and a
        // values() or items() view shows the value a key has when it is pulled
        const value dict = is_val<value_object>(iterable_val) ? iterable_val : as_view->src;
        const int64_t view_kind = is_val<value_object>(iterable_val) ? 0 : as_view->aux[0];
        auto keys = std::make_shared<std::vector<value>>();
        auto olds = std::make_shared<std::vector<value>>();
        for (const auto & kv : dict->as_ordered_object()) { keys->push_back(kv.first); olds->push_back(kv.second); }
        const size_t size0 = keys->size();
        auto cur = std::make_shared<cursor>();
        base = [=](value & out) -> bool {
            if (cur->fin) return false;
            if (dict->as_ordered_object().size() != size0) { cur->fin = true; throw std::runtime_error("RuntimeError: dictionary changed size during iteration"); }
            if (cur->pos >= keys->size()) { cur->fin = true; return false; }
            const size_t j = cur->pos++;
            if (view_kind == 0) { out = (*keys)[j]; return true; }
            value missing;
            value now = dict->at((*keys)[j], missing);
            if (!now) now = (*olds)[j];
            out = view_kind == 1 ? now : value(mk_val<value_tuple>(std::pair<value, value>((*keys)[j], now)));
            return true;
        };
        st->sized = !filtered;
        st->size_fn = [dict, as_view_keep = iterable_val]() -> int64_t {
            if (const auto * va = cast_val<value_array>(as_view_keep)) return static_cast<int64_t>(va->as_array().size());
            return static_cast<int64_t>(dict->as_ordered_object().size());
        };
    } else if (is_val<value_array>(iterable_val) && !is_val<value_tuple>(iterable_val) && array_seq(iterable_val) == value_array_t::SEQ_LIST) {
        auto cur = std::make_shared<cursor>();
        const value live_list = iterable_val;
        base = [=](value & out) -> bool {
            if (cur->fin) return false;
            const auto & arr = live_list->as_array();
            if (cur->pos >= arr.size()) { cur->fin = true; return false; }
            out = arr[cur->pos++];
            return true;
        };
        st->sized = !filtered;
        st->size_fn = [live_list]() -> int64_t { return static_cast<int64_t>(live_list->as_array().size()); };
    } else {
        // a tuple, a range, a str's characters or a generator: the items as they are when the loop starts
        const bool is_gen = is_val<value_array>(iterable_val) && array_seq(iterable_val) == value_array_t::SEQ_GENERATOR;
        auto snap = std::make_shared<std::vector<value>>(is_gen ? py_take_all(iterable_val)->as_array() : iterable_val->as_array());
        auto cur = std::make_shared<cursor>();
        base = [=](value & out) -> bool {
            if (cur->pos >= snap->size()) return false;
            out = (*snap)[cur->pos++];
            return true;
        };
        st->sized = !filtered && !is_gen;
        st->size_fn = [snap]() -> int64_t { return static_cast<int64_t>(snap->size()); };
    }
    if (ctx.is_get_stats) {
        value_t::stats_t::mark_used(iterable_val);
        iterable_val->stats.ops.insert(is_val<value_object>(iterable_val) ? "object_access" : "array_access");
    }
    if (filtered) {
        // with an `if`, Jinja2 loops over (a, b) tuples rebuilt from the targets, so loop.previtem and nextitem are tuples
        st->it.pull = [this, base, &scope, &bind_item, test_expr = &test_expr](value & out) -> bool {
            value current;
            while (base(current)) {
                if (is_val<value_array>(current) && array_seq(current) == value_array_t::SEQ_GENERATOR) current = py_take_all(current);   // unpacked once
                context loop_scope(scope);
                bind_item(loop_scope, current);   // raises here, as Jinja2 does when its generator unpacks the item
                value test_val = (*test_expr)->execute(loop_scope);
                if (!test_val->as_bool()) continue;
                out = is_stmt<tuple_literal>(loopvar) ? rebuild_target(loopvar, current) : current;
                return true;
            }
            return false;
        };
    } else {
        st->it.pull = base;
    }
    struct alive_guard { std::shared_ptr<loop_state> s; ~alive_guard() { s->alive = false; } } guard{st};

    auto result = mk_val<value_array>();

    bool noIteration = true, broke = false;
    value current_item, before_item;
    int64_t i = -1;
    // Jinja2 has one LoopContext for the whole loop, whose properties follow the iteration: a reference kept in a list shows the
    // state of the loop at the time it is read
    value_object loop_obj = mk_val<value_object>();
    loop_obj->has_builtins = false; // loop object has no builtins
    loop_obj->is_loop = true;
    loop_obj->insert("index", mk_val<value_int>(0));
    loop_obj->insert("index0", mk_val<value_int>(0));
    loop_obj->insert("revindex", mk_val<value_undefined>("revindex"));      // length-dependent and lookahead properties are
    loop_obj->insert("revindex0", mk_val<value_undefined>("revindex0"));    // worked out when the body reads them (on_read)
    loop_obj->insert("first", mk_val<value_bool>(true));
    loop_obj->insert("last", mk_val<value_undefined>("last"));
    loop_obj->insert("length", mk_val<value_undefined>("length"));
    loop_obj->insert("depth", mk_val<value_int>(depth + 1));
    loop_obj->insert("depth0", mk_val<value_int>(depth));
    if (recursive) {
        loop_obj->val_call = mk_val<value_func>("loop", [this, &ctx, depth](const func_args & a) -> value {
            if (a.count() != 1 || is_val<value_kwarg>(a.get_pos(0))) throw std::runtime_error("TypeError: loop() takes exactly one argument");
            if (depth + 1 >= JINJA_RECURSIVE_LIMIT) throw std::runtime_error("RecursionError: the loop is nested more than " + std::to_string(JINJA_RECURSIVE_LIMIT) + " levels deep");
            value it = a.get_pos(0);
            return run(ctx, &it, depth + 1);
        });
    }
    loop_obj->insert("previtem", mk_val<value_undefined>("previtem"));
    loop_obj->insert("nextitem", mk_val<value_undefined>("nextitem"));
    loop_obj->insert("cycle", mk_val<value_func>("cycle", [st](const func_args & a) -> value {
        // loop.cycle(a, b, ...): the argument number (index0 % count)
        if (a.count() == 0) throw std::runtime_error("TypeError: no items for cycling given");
        return a.get_pos(static_cast<size_t>(st->index0) % a.count());
    }));
    {
        value_object_t * self = loop_obj.get();
        loop_obj->on_read = [st, self](const std::string & key) {
            const bool all = key.empty();
            if (all || key == "last") self->insert("last", mk_val<value_bool>(!loop_peek(*st)));
            if (all || key == "nextitem") {
                value rv = loop_peek(*st) ? st->it.after : value();
                self->insert("nextitem", rv ? rv : value(mk_val<value_undefined>("there is no next item")));
            }
            if (all || key == "length" || key == "revindex" || key == "revindex0") {
                const int64_t len = loop_length(*st);
                self->insert("length", mk_val<value_int>(len));
                self->insert("revindex", mk_val<value_int>(len - st->index0));
                self->insert("revindex0", mk_val<value_int>(len - st->index0 - 1));
            }
        };
    }
    while (st->it.next(current_item)) {
        ++i;
        st->index0 = i;
        context loop_scope(scope);
        loop_obj->insert("index", mk_val<value_int>(i + 1));
        loop_obj->insert("index0", mk_val<value_int>(i));
        loop_obj->insert("first", mk_val<value_bool>(i == 0));
        for (const char * k : {"revindex", "revindex0", "last", "length", "nextitem"}) loop_obj->insert(k, mk_val<value_undefined>(k));   // not worked out yet
        loop_obj->insert("previtem", i > 0 ? before_item : mk_val<value_undefined>("there is no previous item"));
        loop_scope.set_val("loop", loop_obj);
        bind_item(loop_scope, current_item);
        before_item = current_item;
        try {
            for (auto & stmt : body) {
                value val = exec_output_stmt(stmt, loop_scope);
                result->push_back(output_value(val));
            }
        } catch (const continue_statement::signal &) {
            continue;
        } catch (const break_statement::signal &) {
            broke = true;
            break;
        }
        noIteration = false;
    }
    (void) broke;
    JJ_DEBUG("For loop complete, total iterations: %lld", static_cast<long long>(i + 1));
    if (noIteration) {
        context else_scope(ctx);   // the else body is in the loop's own scope in Jinja2: a set in it does not reach the enclosing one
        for (auto & stmt : default_block) {
            value val = exec_output_stmt(stmt, else_scope);
            result->push_back(output_value(val));
        }
    }

    // convert to string parts
    value_string str = mk_val<value_string>();
    gather_string_parts_recursive(result, str);
    return str;
}

value set_statement::execute_impl(context & ctx) const {
    context block_scope(ctx);   // a block set ({% set x %}..{% endset %}) is a scope of its own
    auto rhs = val ? val->execute(ctx) : exec_statements(body, block_scope);

    if (is_stmt<identifier>(assignee)) {
        // case: {% set my_var = value %}
        auto var_name = cast_stmt<identifier>(assignee)->val;
        JJ_DEBUG("Setting global variable '%s' with value type %s", var_name.c_str(), rhs->type().c_str());
        ctx.set_val(var_name, rhs);

    } else if (is_stmt<tuple_literal>(assignee)) {
        // case: {% set a, b = value %}
        assign_target(assignee, rhs, ctx, " in set");

    } else if (is_stmt<member_expression>(assignee)) {
        // case: {% set ns.my_var = value %}
        auto member = cast_stmt<member_expression>(assignee);
        if (member->computed) {
            throw std::runtime_error("Cannot assign to computed member");
        }
        if (!is_stmt<identifier>(member->property)) {
            throw std::runtime_error("Cannot assign to member with non-identifier property");
        }
        auto prop_name = cast_stmt<identifier>(member->property)->val;

        value object = member->object->execute(ctx);
        if (!is_val<value_object>(object) || !cast_val<value_object>(object)->is_namespace) {
            throw std::runtime_error("TemplateRuntimeError: cannot assign attribute on non-namespace object");
        }
        auto obj_ptr = cast_val<value_object>(object);
        JJ_DEBUG("Setting object property '%s' with value type %s", prop_name.c_str(), rhs->type().c_str());
        obj_ptr->insert(cached_val<value_string>(ctx, member->static_property), rhs);

    } else {
        throw std::runtime_error("Invalid LHS inside assignment expression: " + assignee->type());
    }
    return mk_val<value_undefined>();
}

// Binds a call's arguments to the parameters of a macro the way Jinja2 does: positional arguments in order, keyword
// arguments by name, a parameter that was not passed takes its default or is Undefined, a surplus positional argument, an
// unknown keyword and a doubly given name are TypeErrors
static inline void bind_parameters(const std::string & name, const statements & this_args, const func_args & args, context & ctx, bool uses_varargs = false, bool uses_kwargs = false, bool uses_caller = false) {
    std::vector<value> pos;
    std::vector<std::pair<std::string, value>> kw;
    for (const auto & a : args.get_args()) {
        if (auto * k = cast_val<value_kwarg>(a)) kw.emplace_back(k->key, k->val); else pos.push_back(a);
    }
    JJ_DEBUG("Invoking '%s' with %zu positional and %zu keyword arguments (expected %zu)", name.c_str(), pos.size(), kw.size(), this_args.size());
    std::vector<std::string> names;
    for (const auto & p : this_args) {
        const identifier * id = nullptr;
        if (is_stmt<keyword_argument_expression>(p)) {
            const auto * kwarg = cast_stmt<keyword_argument_expression>(p);
            id = is_stmt<identifier>(kwarg->key) ? cast_stmt<identifier>(kwarg->key) : nullptr;
            if (!id) throw std::runtime_error("Keyword argument key must be an identifier in '" + name + "'");
        } else if (is_stmt<identifier>(p)) {
            id = cast_stmt<identifier>(p);
        } else {
            throw std::runtime_error("Invalid parameter type in '" + name + "'");
        }
        names.push_back(id->val);
    }
    if (pos.size() > names.size()) {
        if (!uses_varargs) throw std::runtime_error("TypeError: macro '" + name + "' takes not more than " + std::to_string(names.size()) + " argument(s)");
        ctx.set_val("varargs", mk_val<value_tuple>(std::vector<value>(pos.begin() + static_cast<std::ptrdiff_t>(names.size()), pos.end())));
        pos.resize(names.size());
    } else if (uses_varargs) {
        ctx.set_val("varargs", mk_val<value_tuple>(std::vector<value>()));
    }
    {
        auto extra = mk_val<value_object>();
        for (const auto & k : kw) {
            if (std::find(names.begin(), names.end(), k.first) == names.end()) {
                if (k.first == "caller" && uses_caller) { ctx.set_val("caller", k.second); continue; }
                if (k.first == "caller" && !uses_kwargs) throw std::runtime_error("TypeError: macro '" + name + "' was invoked with two values for the special caller argument. This is most likely a bug.");
                if (!uses_kwargs) throw std::runtime_error("TypeError: macro '" + name + "' takes no keyword argument '" + k.first + "'");
                extra->insert(k.first, k.second);
            }
        }
        if (uses_kwargs) ctx.set_val("kwargs", extra);
    }
    // Jinja2: the arguments that were passed are bound first, the missing ones are Undefined until their default runs (in order),
    // so a default that names its own parameter (m(x=x)) or a later one that was not passed sees an Undefined, not an outer x
    std::vector<bool> missing(names.size(), false);
    for (size_t i = 0; i < names.size(); ++i) {
        const value * given = nullptr;
        for (const auto & k : kw) if (k.first == names[i]) given = &k.second;
        if (i < pos.size()) {
            if (given) throw std::runtime_error("TypeError: macro '" + name + "' got multiple values for argument '" + names[i] + "'");
            ctx.set_val(names[i], pos[i]);
        } else if (given) {
            ctx.set_val(names[i], *given);
        } else {
            missing[i] = true;
            ctx.set_val(names[i], mk_val<value_undefined>(names[i]));
        }
    }
    for (size_t i = 0; i < names.size(); ++i) {
        if (missing[i] && is_stmt<keyword_argument_expression>(this_args[i])) {
            ctx.set_val(names[i], cast_stmt<keyword_argument_expression>(this_args[i])->val->execute(ctx));
        }
    }
}

value macro_statement::execute_impl(context & ctx) const {
    if (!is_stmt<identifier>(this->name)) {
        throw std::runtime_error("Macro name must be an identifier");
    }
    std::string name = cast_stmt<identifier>(this->name)->val;

    // Jinja2 resolves the free names of a macro where it is DEFINED (not where it is called): a macro at the top level sees the
    // template's own variables (looked up at call time), never the locals of its caller; one defined inside a loop or another
    // macro sees a copy of the scope it was defined in
    context * def_root = ctx.is_root() ? &ctx : nullptr;
    context * def_live = &ctx;   // a macro called while its defining scope still exists sees that scope as it is NOW, like a closure
    const std::weak_ptr<bool> def_alive = def_root ? std::weak_ptr<bool>() : ctx.alive_token();
    std::shared_ptr<context> def_snap = def_root ? nullptr : std::make_shared<context>(ctx.snapshot());
    auto self_box = std::make_shared<std::weak_ptr<value_t>>();

    const func_handler func = [this, name, def_root, def_live, def_alive, def_snap, self_box](const func_args & args) -> value {
        if (args.ctx.macro_depth >= JINJA_RECURSIVE_LIMIT) {
            throw std::runtime_error("macro calls are nested more than " + std::to_string(JINJA_RECURSIVE_LIMIT) + " levels deep");
        }
        const auto alive = def_alive.lock();
        const context & lexical = def_root ? *def_root : (alive && *alive) ? *def_live : *def_snap;
        context macro_ctx(lexical); // new scope for macro execution
        macro_ctx.macro_depth = args.ctx.macro_depth + 1;
        if (def_snap) {
            if (value self = self_box->lock()) macro_ctx.set_val(name, self);   // a nested macro can call itself
        }
        // a call block hands its caller to the macro as the keyword argument `caller` (so does a plain `m(caller=x)`): a macro that
        // loads the name takes it, one that collects keyword arguments gets it in `kwargs`, any other refuses ("two values")
        func_args kwcaller(args.ctx);
        const func_args * bind_args = &args;
        if (args.ctx.pending_caller) {
            for (const auto & a : args.get_args()) {
                if (const auto * k = cast_val<value_kwarg>(a); k && k->key == "caller") throw std::runtime_error("TypeError: got multiple values for keyword argument 'caller'");
            }
            kwcaller.func_name = args.func_name;
            for (const auto & a : args.get_args()) kwcaller.push_back(a);
            kwcaller.push_back(mk_val<value_kwarg>("caller", args.ctx.pending_caller));
            bind_args = &kwcaller;
        }
        bind_parameters(name, this->args, *bind_args, macro_ctx, this->uses_varargs, this->uses_kwargs, this->uses_caller);

        // execute macro body
        JJ_DEBUG("Executing macro '%s' body with %zu statements", name.c_str(), this->body.size());
        auto res = exec_statements(this->body, macro_ctx);
        JJ_DEBUG("Macro '%s' execution complete, result: %s", name.c_str(), res->val_str.str().c_str());
        return res;
    };

    JJ_DEBUG("Defining macro '%s' with %zu parameters", name.c_str(), args.size());
    value_func fv = mk_val<value_func>(name, func);
    fv->is_macro = true;
    fv->macro_catch_kwargs = uses_kwargs;
    fv->macro_catch_varargs = uses_varargs;
    fv->macro_caller = uses_caller;
    for (const auto & a : this->args) {
        if (const auto * id = cast_stmt<identifier>(a)) fv->macro_args.push_back(id->val);
        else if (const auto * kw = cast_stmt<keyword_argument_expression>(a)) { if (const auto * kid = cast_stmt<identifier>(kw->key)) fv->macro_args.push_back(kid->val); }
    }
    *self_box = fv;
    ctx.set_val(name, fv);
    return mk_val<value_undefined>();
}

value call_statement::execute_impl(context & ctx) const {
    auto call_expr = cast_stmt<call_expression>(this->call);
    if (!call_expr) {
        throw std::runtime_error("Call statement requires a valid call expression");
    }

    value callee_val = call_expr->callee->execute(ctx);
    if (!is_val<value_func>(callee_val)) {
        throw std::runtime_error((callee_val->is_undefined() ? "UndefinedError: " : "TypeError: ") + std::string("Callee is not a function: got ") + callee_val->type());
    }
    auto * callee_func = cast_val<value_func>(callee_val);

    // caller() can be saved and called after this scope ended, it owns a snapshot of the variables
    auto caller_ctx = std::make_shared<context>(ctx.snapshot());

    const func_handler func = [this, caller_ctx](const func_args & args) -> value {
        if (args.ctx.macro_depth >= JINJA_RECURSIVE_LIMIT) {
            throw std::runtime_error("macro calls are nested more than " + std::to_string(JINJA_RECURSIVE_LIMIT) + " levels deep");
        }
        context block_ctx(*caller_ctx); // new scope for block execution
        block_ctx.macro_depth = args.ctx.macro_depth + 1;

        bind_parameters("caller", this->caller_args, args, block_ctx);

        JJ_DEBUG("Executing call body with %zu statements", this->body.size());
        auto res = exec_statements(this->body, block_ctx);
        JJ_DEBUG("Call body execution complete, result: %s", res->val_str.str().c_str());
        return res;
    };

    context call_ctx(ctx);
    value_func caller_fn = mk_val<value_func>("", func);   // a call block is an anonymous Macro: <Macro anonymous>
    caller_fn->is_macro = true;
    for (const auto & a : this->caller_args) {
        if (const auto * id = cast_stmt<identifier>(a)) caller_fn->macro_args.push_back(id->val);
        else if (const auto * kw = cast_stmt<keyword_argument_expression>(a)) { if (const auto * kid = cast_stmt<identifier>(kw->key)) caller_fn->macro_args.push_back(kid->val); }
    }
    call_ctx.pending_caller = caller_fn;

    func_args args(call_ctx);
    exec_call_args(ctx, call_expr->args, args);

    JJ_DEBUG("Calling macro '%s' with %zu arguments", callee_func->name.c_str(), args.count());
    return callee_func->invoke(args);
}

member_expression::member_expression(statement_ptr && object, statement_ptr && property, bool computed) :
    object(std::move(object)),
    property(std::move(property)),
    computed(computed) {
    chk_type<expression>(this->object);
    chk_type<expression>(this->property);
    if (!computed) {
        if (const auto * id = cast_stmt<identifier>(this->property)) {
            static_property = id->key;
        }
    }
}

// Jinja2 folds a subscript of constants (`[1,2,3][1.0:]`, `{'a':1}[1:]`) when it compiles the template, and its getitem turns a
// TypeError or LookupError into an Undefined there; with a variable the same subscript raises. Reproduce the fold.
value member_expression::execute_impl(context & ctx) const {
    try {
        return execute_member(ctx);
    } catch (const std::runtime_error & e) {
        const std::string what = e.what();
        const bool swallowed = what.rfind("TypeError", 0) == 0 || what.rfind("KeyError", 0) == 0 || what.rfind("IndexError", 0) == 0;
        // (only where the whole output expression is constant: `{(1)[1:]}` prints '', but `{% set v = (1)[1:] %}`, `{% if (1)[1:] %}` and
        // `{(1)[1:] ~ x}` run the subscript and raise)
        if (swallowed && computed && ctx.output_root && kj_is_const_expr(ctx.output_root, ctx)) return mk_val<value_undefined>("object_property");
        throw;
    }
}

value member_expression::execute_member(context & ctx) const {
    value object = this->object->execute(ctx);

    value property;
    if (this->computed) {
        // syntax: obj[expr]
        JJ_DEBUG("Member expression, computing property type %s", this->property->type().c_str());

        if (is_stmt<slice_expression>(this->property)) {
            // Python's obj[start:stop:step] (Jinja2 getitem): the bounds must be int, bool or none, anything else is a TypeError
            // inside the subscript that environment.getitem turns into an Undefined; a step of 0 is a ValueError
            auto s = cast_stmt<slice_expression>(this->property);
            value step_val  = s->step_expr  ? s->step_expr->execute(ctx)  : mk_val<value_none>();
            value start_val = s->start_expr ? s->start_expr->execute(ctx) : mk_val<value_none>();
            value stop_val  = s->stop_expr  ? s->stop_expr->execute(ctx)  : mk_val<value_none>();
            // Jinja2 compiles obj[a:b] to a plain Python subscript (no Undefined fallback at run time), so all of these are errors
            // (a subscript of literals alone is folded at compile time and prints an empty string instead: Known gaps)
            if (object->is_undefined()) throw std::runtime_error("UndefinedError: an undefined value cannot be sliced");
            if (array_seq(object) == value_array_t::SEQ_GENERATOR || array_seq(object) == value_array_t::SEQ_DICT_VIEW) {
                throw std::runtime_error("TypeError: '" + py_type_name(object) + "' object is not subscriptable");
            }
            if (is_val<value_object>(object)) throw std::runtime_error("KeyError: slice(...)");
            const bool seq = is_val<value_array>(object) || is_val<value_string>(object);
            if (!seq) throw std::runtime_error("TypeError: '" + py_type_name(object) + "' object is not subscriptable");
            auto idx_ok = [](const value & v) { return is_val<value_none>(v) || is_val<value_int>(v) || is_val<value_bool>(v); };
            auto bad_bound = [](const value & v) -> std::runtime_error {
                if (v->is_undefined()) return std::runtime_error("UndefinedError: an undefined value used as a slice bound");
                return std::runtime_error("TypeError: slice indices must be integers or None or have an __index__ method");
            };
            if (!idx_ok(step_val)) throw bad_bound(step_val);
            int64_t step = is_val<value_none>(step_val) ? 1 : step_val->as_int();
            if (step == 0) throw std::runtime_error("ValueError: slice step cannot be zero");
            if (!idx_ok(start_val)) throw bad_bound(start_val);
            if (!idx_ok(stop_val)) throw bad_bound(stop_val);
            std::vector<std::string> chars;
            int64_t len;
            if (is_val<value_string>(object)) {
                chars = utf8_chars(cast_val<value_string>(object)->val_str.str());
                len = static_cast<int64_t>(chars.size());
            } else {
                len = static_cast<int64_t>(object->as_array().size());
            }
            const int64_t lower = step < 0 ? -1 : 0, upper = step < 0 ? len - 1 : len;
            auto adjust = [&](const value & v, int64_t dflt) {
                if (is_val<value_none>(v)) return dflt;
                int64_t x = v->as_int();
                if (x < 0) { x += len; if (x < lower) x = lower; }
                else if (x > upper) x = upper;
                return x;
            };
            const int64_t b0 = adjust(start_val, step < 0 ? upper : lower), e0 = adjust(stop_val, step < 0 ? lower : upper);
            std::vector<int64_t> pick;
            if (step > 0) { for (int64_t i = b0; i < e0; i += step) pick.push_back(i); }
            else { for (int64_t i = b0; i > e0; i += step) pick.push_back(i); }
            if (is_val<value_string>(object)) {
                std::string out;
                for (int64_t i : pick) out += chars[static_cast<size_t>(i)];
                return mk_val<value_string>(out);
            }
            std::vector<value> items;
            const auto & src = object->as_array();
            for (int64_t i : pick) items.push_back(src[static_cast<size_t>(i)]);
            if (is_val<value_tuple>(object)) return mk_val<value_tuple>(std::move(items));
            auto res = mk_val<value_array>(std::move(items));
            if (array_seq(object) == value_array_t::SEQ_RANGE) {   // a slice of a range is a range
                const auto * r = cast_val<value_array>(object);
                res->seq = value_array_t::SEQ_RANGE;
                res->aux[0] = r->aux[0] + b0 * r->aux[2];
                res->aux[1] = r->aux[0] + e0 * r->aux[2];
                res->aux[2] = r->aux[2] * step;
            }
            return res;
        } else {
            property = this->property->execute(ctx);
        }
    } else if (is_stmt<integer_literal>(this->property)) {
        // syntax: obj.index
        property = this->property->execute(ctx);
        if (property->as_int() < 0) {
            throw std::runtime_error("Static member property cannot be negative");
        }
    } else {
        // syntax: obj.prop
        if (!is_stmt<identifier>(this->property)) {
            throw std::runtime_error("Static member property must be an identifier");
        }
        property = cached_val<value_string>(ctx, static_property);
        const auto & prop = cast_stmt<identifier>(this->property)->val;
        JJ_DEBUG("Member expression, object type %s, static property '%s'", object->type().c_str(), prop.c_str());

        // behavior of jinja2: obj having prop as a built-in function AND 'prop', as an object key,
        // then obj.prop returns the built-in function, not the property value.
        // while obj['prop'] returns the property value.
        // example: {"obj": {"items": 123}} -> obj.items is the built-in function, obj['items'] is 123

        value val = py_get_attr(object, prop);   // Python's methods and attributes only: the filter names are not attributes
        if (val) {
            return val;
        }
        // else, fallthrough to normal property access below
    }

    JJ_DEBUG("Member expression on object type %s, property type %s", object->type().c_str(), property->type().c_str());
    value val;

    // (an Undefined object raises for any key, an Undefined one too: nosuch[nosuch] is an UndefinedError, below)
    if (property->is_undefined() && !is_val<value_undefined>(object) && !(is_val<value_object>(object) && !cast_val<value_object>(object)->is_status)) {   // a dict may hold an Undefined key
        JJ_DEBUG("%s", "Member expression property is undefined, returning undefined");
        return mk_val<value_undefined>("object_property");
    }

    if ((!property->is_hashable() || !property->is_immutable()) && !is_val<value_undefined>(object)) {
        // d[[0]]: TypeError: unhashable type, which Jinja2's getitem turns into an Undefined
        return mk_val<value_undefined>("object_property");
    }

    if (is_val<value_undefined>(object)) {
        // Jinja2's default Undefined raises for any attribute or item of an undefined value, also in front of |default
        throw std::runtime_error("UndefinedError: " + object->type() + " has no attribute or item '" + property->as_string().str() + "'");

    } else if (is_val<value_object>(object) && cast_val<value_object>(object)->is_status) {
        val = py_status_get(object, property);   // GetStatusWrapper.__getitem__: str(key).strip(); a missing one is a KeyError, so Undefined here
    } else if (is_val<value_object>(object)) {
        val = object->find(property);
        if (!val || is_val<value_undefined>(val)) {
            val = py_get_attr(object, value_to_py_str(property));   // d['items'] with no such key is the method
        }
        JJ_DEBUG("Accessed property '%s' value, got type: %s", property->as_string().str().c_str(), val->type().c_str());

    } else if (array_seq(object) == value_array_t::SEQ_GENERATOR || array_seq(object) == value_array_t::SEQ_DICT_VIEW) {
        // a generator and a dict view have no __getitem__ and no attributes of a list: Undefined
    } else if (is_val<value_array>(object) || is_val<value_string>(object)) {
        if (is_val<value_int>(property) || is_val<value_bool>(property)) {
            int64_t index = property->as_int();
            JJ_DEBUG("Accessing %s index %d", object->type().c_str(), (int)index);
            if (is_val<value_array>(object)) {
                const auto * arr = cast_val<value_array>(object);
                const auto count = arr->as_array().size();
                if (index < 0) {
                    // Avoid negating INT64_MIN.
                    const uint64_t distance = static_cast<uint64_t>(-(index + 1)) + 1;
                    if (distance <= count) {
                        val = arr->as_array().at(static_cast<size_t>(count - distance));
                    }
                } else if (static_cast<uint64_t>(index) < count) {
                    val = arr->as_array().at(static_cast<size_t>(index));
                }
            } else { // value_string: an index counts code points, a negative one from the end
                const std::string str = cast_val<value_string>(object)->val_str.str();
                std::vector<size_t> starts;   // byte offset of each code point
                for (size_t b = 0; b < str.size(); b++) {
                    if ((static_cast<unsigned char>(str[b]) & 0xC0) != 0x80) starts.push_back(b);
                }
                const int64_t count = static_cast<int64_t>(starts.size());
                const int64_t at = index < 0 ? index + count : index;
                if (at >= 0 && at < count) {
                    const size_t from = starts[static_cast<size_t>(at)];
                    const size_t to = at + 1 < count ? starts[static_cast<size_t>(at) + 1] : str.size();
                    val = mk_val<value_string>(str.substr(from, to - from));
                }
            }

        } else if (is_val<value_string>(property)) {
            auto key = property->as_string().str();
            JJ_DEBUG("Accessing %s built-in '%s'", is_val<value_array>(object) ? "array" : "string", key.c_str());
            val = py_get_attr(object, key);

        }
    } else if (is_val<value_string>(property)) {
        // None, a number, a bool, a function: an attribute that does not exist is Undefined
        val = py_get_attr(object, property->as_string().str());
    }   // any other subscript of a non-container (none[0], 5[1]) is Undefined: Jinja2 swallows the TypeError

    if (!val) {
        val = mk_val<value_undefined>("object_property");
    }
    if (ctx.is_get_stats && object && property) {
        value_t::stats_t::mark_used(val);
        value_t::stats_t::mark_used(object);
        value_t::stats_t::mark_used(property);
        if (is_val<value_object>(object) || is_val<value_string>(property) || is_val<value_float>(property) || is_val<value_array>(property) || is_val<value_none>(property)) {
            object->stats.ops.insert("object_access");
        } else if (is_val<value_int>(property) || is_val<value_bool>(property)) {
            object->stats.ops.insert("array_access");
        }
    }

    return val;
}

value call_expression::execute_impl(context & ctx) const {
    // Python evaluates the callee (the receiver of a method, with the attribute lookup) before the arguments: an argument that changes
    // what the receiver read, or a receiver with a side effect, shows it
    value callee_val = callee->execute(ctx);
    func_args args(ctx);
    exec_call_args(ctx, this->args, args);
    if (is_val<value_object>(callee_val) && cast_val<value_object>(callee_val)->val_call) callee_val = cast_val<value_object>(callee_val)->val_call;   // loop(...)
    if (!is_val<value_func>(callee_val)) {
        throw std::runtime_error((callee_val->is_undefined() ? "UndefinedError: " : "TypeError: ") + std::string("Callee is not a function: got ") + callee_val->type());
    }
    auto * callee_func = cast_val<value_func>(callee_val);
    JJ_DEBUG("Calling function '%s' with %zu arguments", callee_func->name.c_str(), args.count());
    return callee_func->invoke(args);
}

value keyword_argument_expression::execute_impl(context & ctx) const {
    if (!is_stmt<identifier>(key)) {
        throw std::runtime_error("Keyword argument key must be identifiers");
    }

    std::string k = cast_stmt<identifier>(key)->val;
    JJ_DEBUG("Keyword argument expression key: %s, value: %s", k.c_str(), val->type().c_str());

    value v = val->execute(ctx);
    JJ_DEBUG("Keyword argument value executed, type: %s", v->type().c_str());

    return mk_val<value_kwarg>(k, v);
}

std::string runtime::debug_dump_program(const program & prog, const std::string & src) {
    std::ostringstream oss;
    size_t lvl = 0;
    context ctx;
    ctx.src.reset(new std::string(src));

    auto indent = [](size_t lvl) -> std::string {
        return std::string(lvl * 2, ' ');
    };

    ctx.visitor = [&](bool is_leaf, const statement * node, std::vector<visitor_pair> children) {
        oss << indent(lvl) << node->type() << ":\n";
        lvl++;
        if (is_leaf) {
            const auto & pos = node->pos;
            oss << indent(lvl) << "(leaf) at " << get_line_col(src, pos) << " in source:\n";
            std::string snippet = peak_source(src, pos);
            string_replace_all(snippet, "\n", "\n" + indent(lvl));
            oss << indent(lvl) << snippet << "\n";
        } else {
            for (auto & [label, children_vec] : children) {
                oss << indent(lvl) << label << ":\n";
                lvl++;
                if (children_vec.empty()) {
                    oss << indent(lvl) << "<empty>\n\n";
                } else {
                    for (auto * child : children_vec) {
                        if (!child) {
                            continue;
                        }
                        child->visit(ctx);
                    }
                }
                lvl--;
            }
        }
        lvl--;
    };

    for (const auto & stmt : prog.body) {
        stmt->visit(ctx);
    }

    return oss.str();
}

} // namespace jinja
