#include "lexer.h"
#include "runtime.h"
#include "pyfmt.h"
#include "pymethods.h"
#include "value.h"
#include "utils.h"

#include <algorithm>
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
        result->push_back(output_value(stmt->execute(ctx)));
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

static void ensure_key_type_allowed(const value & val) {
    if (!val->is_hashable()) {
        throw std::runtime_error("Type: " + val->type() + " is not allowed as object key");
    }
}

// execute with error handling
value statement::execute(context & ctx) const {
    std::exception_ptr pending;
    std::string message;
    try {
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
    if (builtin != builtins.end()) {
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

    // str % value: printf-style formatting, whatever the right operand is (None and Undefined included)
    if (op.value == "%" && is_val<value_string>(left_val)) {
        return mk_val<value_string>(py_percent_format(left_val->as_string().str(), right_val));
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
            for (int64_t i = 0; i < repeat; ++i) res->val_str.append(seq->as_string());
            return res;
        }
        std::vector<value> items;
        if (repeat > 0 && seq->as_array().size() * static_cast<uint64_t>(repeat) > 100000000ULL) {
            throw std::runtime_error("MemoryError: the repeated sequence is too large");
        }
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
    if (is_val<value_object>(right_val)) {
        // case: key in {key: value}
        bool member = test_is_in();
        if (op.value == "in") {
            return mk_val<value_bool>(member);
        } else if (op.value == "not in") {
            return mk_val<value_bool>(!member);
        }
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
            const bool lv = b->left->execute(ctx)->as_bool();
            if (b->op.value == "and" ? !lv : lv) return true;
        }
        return kj_is_const_expr(b->right.get(), ctx);
    }
    if (auto t = dynamic_cast<const ternary_expression *>(st)) {   // CondExpr.as_const: the test and the branch it picks
        if (!kj_is_const_expr(t->condition.get(), ctx)) return false;
        return t->condition->execute(ctx)->as_bool() ? kj_is_const_expr(t->true_expr.get(), ctx) : kj_is_const_expr(t->false_expr.get(), ctx);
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
        return true;
    }
    return false;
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
    return exec_binary_op(ctx, op, std::move(left_val), right->execute(ctx));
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
                args.push_back(mk_val<value_kwarg>(pair.first->as_string().str(), pair.second));
            }
        } else {
            if (!is_val<value_array>(val)) {
                throw std::runtime_error("Argument after * must be an array, got " + val->type());
            }
            for (const auto & item : val->as_array()) {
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
    auto body_val = exec_statements(body, ctx);
    value_string parts = mk_val<value_string>();
    gather_string_parts_recursive(body_val, parts);

    JJ_DEBUG("FilterStatement: applying filter to body string of length %zu", parts->val_str.length());
    return apply_filter(ctx, filter, parts);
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

    auto res = it->second(args);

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
            out->push_back(output_value(stmt->execute(ctx)));
        }
    } else {
        for (auto & stmt : alternate) {
            JJ_DEBUG("IF --> Executing ELSE body, current block: %s", stmt->type().c_str());
            out->push_back(output_value(stmt->execute(ctx)));
        }
    }
    // convert to string parts
    value_string str = mk_val<value_string>();
    gather_string_parts_recursive(out, str);
    return str;
}

value for_statement::execute_impl(context & ctx) const {
    context scope(ctx); // new scope for loop variables

    const jinja::select_expression * select_expr = cast_stmt<select_expression>(iterable);
    statement_ptr test_expr_nullptr;

    const statement_ptr & iter_expr = select_expr ? select_expr->lhs : iterable;
    const statement_ptr & test_expr = select_expr ? select_expr->test : test_expr_nullptr;

    JJ_DEBUG("Executing for statement, iterable type: %s", iter_expr->type().c_str());

    value iterable_val = iter_expr->execute(scope);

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
    if (!is_val<value_array>(iterable_val) && !is_val<value_object>(iterable_val)) {
        throw std::runtime_error("TypeError: '" + py_type_name(iterable_val) + "' object is not iterable: expected iterable or object type in for loop: got " + iterable_val->type());
    }

    std::vector<value> items;
    if (is_val<value_object>(iterable_val)) {
        JJ_DEBUG("%s", "For loop over object keys");
        auto & obj = iterable_val->as_ordered_object();
        for (auto & p : obj) {
            auto tuple = mk_val<value_tuple>(p);
            items.push_back(std::move(tuple));
        }
        if (ctx.is_get_stats) {
            value_t::stats_t::mark_used(iterable_val);
            iterable_val->stats.ops.insert("object_access");
        }
    } else {
        JJ_DEBUG("%s", "For loop over array items");
        auto & arr = iterable_val->as_array();
        for (const auto & item : arr) {
            items.push_back(item);
        }
        if (ctx.is_get_stats) {
            value_t::stats_t::mark_used(iterable_val);
            iterable_val->stats.ops.insert("array_access");
        }
    }

    std::vector<std::function<void(context &)>> scope_update_fns;

    std::vector<value> filtered_items;
    for (size_t i = 0; i < items.size(); ++i) {
        value current = items[i];

        std::function<void(context&)> scope_update_fn = [](context &) { /* no-op */};
        if (is_stmt<identifier>(loopvar)) {
            auto id = cast_stmt<identifier>(loopvar)->val;

            if (is_val<value_object>(iterable_val)) {
                // case example: {% for key in dict %}
                current = items[i]->as_array()[0];
                scope_update_fn = [id, &items, i](context & ctx) {
                    ctx.set_val(id, items[i]->as_array()[0]);
                };
            } else {
                // case example: {% for item in list %}
                scope_update_fn = [id, &items, i](context & ctx) {
                    ctx.set_val(id, items[i]);
                };
            }

        } else if (is_stmt<tuple_literal>(loopvar)) {
            // case example: {% for key, value in dict %}
            auto tuple = cast_stmt<tuple_literal>(loopvar);
            if (!is_val<value_array>(current)) {
                throw std::runtime_error("Cannot unpack non-iterable type: " + current->type());
            }
            auto & c_arr = current->as_array();
            if (tuple->val.size() != c_arr.size()) {
                throw std::runtime_error(std::string("Too ") + (tuple->val.size() > c_arr.size() ? "few" : "many") + " items to unpack");
            }
            scope_update_fn = [tuple, &items, i](context & ctx) {
                auto & c_arr = items[i]->as_array();
                for (size_t j = 0; j < tuple->val.size(); ++j) {
                    if (!is_stmt<identifier>(tuple->val[j])) {
                        throw std::runtime_error("Cannot unpack non-identifier type: " + tuple->val[j]->type());
                    }
                    auto id = cast_stmt<identifier>(tuple->val[j])->val;
                    ctx.set_val(id, c_arr[j]);
                }
            };

        } else {
            throw std::runtime_error("Invalid loop variable(s): " + loopvar->type());
        }

        if (select_expr && test_expr) {
            context loop_scope(scope);
            scope_update_fn(loop_scope);
            value test_val = test_expr->execute(loop_scope);
            if (!test_val->as_bool()) {
                continue;
            }
        }
        JJ_DEBUG("For loop: adding item type %s at index %zu", current->type().c_str(), i);
        filtered_items.push_back(current);
        scope_update_fns.push_back(scope_update_fn);
    }
    JJ_DEBUG("For loop: %zu items after filtering", filtered_items.size());

    auto result = mk_val<value_array>();

    bool noIteration = true;
    for (size_t i = 0; i < filtered_items.size(); i++) {
        JJ_DEBUG("For loop iteration %zu/%zu", i + 1, filtered_items.size());
        context loop_scope(scope);
        value_object loop_obj = mk_val<value_object>();
        loop_obj->has_builtins = false; // loop object has no builtins
        loop_obj->insert("index", mk_val<value_int>(i + 1));
        loop_obj->insert("index0", mk_val<value_int>(i));
        loop_obj->insert("revindex", mk_val<value_int>(filtered_items.size() - i));
        loop_obj->insert("revindex0", mk_val<value_int>(filtered_items.size() - i - 1));
        loop_obj->insert("first", mk_val<value_bool>(i == 0));
        loop_obj->insert("last", mk_val<value_bool>(i == filtered_items.size() - 1));
        loop_obj->insert("length", mk_val<value_int>(filtered_items.size()));
        loop_obj->insert("previtem", i > 0 ? filtered_items[i - 1] : mk_val<value_undefined>("previtem"));
        loop_obj->insert("nextitem", i < filtered_items.size() - 1 ? filtered_items[i + 1] : mk_val<value_undefined>("nextitem"));
        loop_obj->insert("cycle", mk_val<value_func>("cycle", [i](const func_args & a) -> value {
            // loop.cycle(a, b, ...): the argument number (index0 % count)
            if (a.count() == 0) throw std::runtime_error("TypeError: no items for cycling given");
            return a.get_pos(i % a.count());
        }));
        loop_scope.set_val("loop", loop_obj);
        scope_update_fns[i](loop_scope);
        try {
            for (auto & stmt : body) {
                value val = stmt->execute(loop_scope);
                result->push_back(output_value(val));
            }
        } catch (const continue_statement::signal &) {
            continue;
        } catch (const break_statement::signal &) {
            break;
        }
        noIteration = false;
    }

    JJ_DEBUG("For loop complete, total iterations: %zu", filtered_items.size());
    if (noIteration) {
        for (auto & stmt : default_block) {
            value val = stmt->execute(ctx);
            result->push_back(output_value(val));
        }
    }

    // convert to string parts
    value_string str = mk_val<value_string>();
    gather_string_parts_recursive(result, str);
    return str;
}

value set_statement::execute_impl(context & ctx) const {
    auto rhs = val ? val->execute(ctx) : exec_statements(body, ctx);

    if (is_stmt<identifier>(assignee)) {
        // case: {% set my_var = value %}
        auto var_name = cast_stmt<identifier>(assignee)->val;
        JJ_DEBUG("Setting global variable '%s' with value type %s", var_name.c_str(), rhs->type().c_str());
        ctx.set_val(var_name, rhs);

    } else if (is_stmt<tuple_literal>(assignee)) {
        // case: {% set a, b = value %}
        auto tuple = cast_stmt<tuple_literal>(assignee);
        if (!is_val<value_array>(rhs)) {
            throw std::runtime_error("Cannot unpack non-iterable type in set: " + rhs->type());
        }
        auto & arr = rhs->as_array();
        if (arr.size() != tuple->val.size()) {
            throw std::runtime_error(std::string("Too ") + (tuple->val.size() > arr.size() ? "few" : "many") + " items to unpack in set");
        }
        for (size_t i = 0; i < tuple->val.size(); ++i) {
            auto & elem = tuple->val[i];
            if (!is_stmt<identifier>(elem)) {
                throw std::runtime_error("Cannot unpack to non-identifier in set: " + elem->type());
            }
            auto var_name = cast_stmt<identifier>(elem)->val;
            ctx.set_val(var_name, arr[i]);
        }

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
        if (!is_val<value_object>(object)) {
            throw std::runtime_error("Cannot assign to member of non-object");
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
static inline void bind_parameters(const std::string & name, const statements & this_args, const func_args & args, context & ctx) {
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
        throw std::runtime_error("TypeError: macro '" + name + "' takes not more than " + std::to_string(names.size()) + " argument(s)");
    }
    for (const auto & k : kw) {
        if (std::find(names.begin(), names.end(), k.first) == names.end()) {
            throw std::runtime_error("TypeError: macro '" + name + "' takes no keyword argument '" + k.first + "'");
        }
    }
    for (size_t i = 0; i < names.size(); ++i) {
        const value * given = nullptr;
        for (const auto & k : kw) if (k.first == names[i]) given = &k.second;
        if (i < pos.size()) {
            if (given) throw std::runtime_error("TypeError: macro '" + name + "' got multiple values for argument '" + names[i] + "'");
            ctx.set_val(names[i], pos[i]);
        } else if (given) {
            ctx.set_val(names[i], *given);
        } else if (is_stmt<keyword_argument_expression>(this_args[i])) {
            ctx.set_val(names[i], cast_stmt<keyword_argument_expression>(this_args[i])->val->execute(ctx));   // in the macro's scope: a default can use an earlier parameter
        } else {
            ctx.set_val(names[i], mk_val<value_undefined>(names[i]));
        }
    }
}

value macro_statement::execute_impl(context & ctx) const {
    if (!is_stmt<identifier>(this->name)) {
        throw std::runtime_error("Macro name must be an identifier");
    }
    std::string name = cast_stmt<identifier>(this->name)->val;

    const func_handler func = [this, name](const func_args & args) -> value {
        if (args.ctx.macro_depth >= JINJA_RECURSIVE_LIMIT) {
            throw std::runtime_error("macro calls are nested more than " + std::to_string(JINJA_RECURSIVE_LIMIT) + " levels deep");
        }
        context macro_ctx(args.ctx); // new scope for macro execution
        macro_ctx.macro_depth = args.ctx.macro_depth + 1;

        bind_parameters(name, this->args, args, macro_ctx);

        // execute macro body
        JJ_DEBUG("Executing macro '%s' body with %zu statements", name.c_str(), this->body.size());
        auto res = exec_statements(this->body, macro_ctx);
        JJ_DEBUG("Macro '%s' execution complete, result: %s", name.c_str(), res->val_str.str().c_str());
        return res;
    };

    JJ_DEBUG("Defining macro '%s' with %zu parameters", name.c_str(), args.size());
    ctx.set_val(name, mk_val<value_func>(name, func));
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
    call_ctx.set_val("caller", mk_val<value_func>("caller", func));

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

value member_expression::execute_impl(context & ctx) const {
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
            return is_val<value_tuple>(object) ? mk_val<value_tuple>(std::move(items)) : mk_val<value_array>(std::move(items));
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

    if (property->is_undefined()) {
        JJ_DEBUG("%s", "Member expression property is undefined, returning undefined");
        return mk_val<value_undefined>("object_property");
    }

    ensure_key_type_allowed(property);

    if (is_val<value_undefined>(object)) {
        // Jinja2's default Undefined raises for any attribute or item of an undefined value, also in front of |default
        throw std::runtime_error("UndefinedError: " + object->type() + " has no attribute or item '" + property->as_string().str() + "'");

    } else if (is_val<value_object>(object)) {
        val = object->find(property);
        if (!val || is_val<value_undefined>(val)) {
            val = py_get_attr(object, property->as_string().str());   // d['items'] with no such key is the method
        }
        JJ_DEBUG("Accessed property '%s' value, got type: %s", property->as_string().str().c_str(), val->type().c_str());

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
    // gather arguments
    func_args args(ctx);
    exec_call_args(ctx, this->args, args);
    // execute callee
    value callee_val = callee->execute(ctx);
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
