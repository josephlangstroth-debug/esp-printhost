#include "lexer.h"
#include "runtime.h"
#include "parser.h"

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#define FILENAME "jinja-parser"

namespace jinja {

// Helper to check type without asserting (useful for logic)
template<typename T>
static bool is_type(const statement_ptr & ptr) {
    return dynamic_cast<const T*>(ptr.get()) != nullptr;
}

class parser {
    const std::vector<token> & tokens;
    size_t current = 0;
    int depth = 0;

    struct depth_guard {
        parser & p;
        depth_guard(parser & p) : p(p) {
            if (++p.depth > JINJA_RECURSIVE_LIMIT) {
                throw parser_exception("Parser Error: template is nested more than " + std::to_string(JINJA_RECURSIVE_LIMIT) + " levels deep", p.source, p.peek().pos);
            }
        }
        ~depth_guard() { p.depth--; }
    };

    std::string source; // for error reporting
    int for_depth = 0;  // for statements around the current position (a `loop` target inside one is an error)

    struct for_guard {
        parser & p;
        for_guard(parser & p) : p(p) { p.for_depth++; }
        ~for_guard() { p.for_depth--; }
    };

    // Jinja2's parse_assign_target(): a name (not true/false/none), a tuple of targets, and for `set` a `name.attr` of a namespace
    static void check_const_name(const std::string & name) {
        static const char * const consts[] = {"true", "false", "none", "True", "False", "None"};
        for (const char * c : consts) if (name == c) throw std::runtime_error("TemplateSyntaxError: can't assign to constant '" + name + "'");
    }
    void check_target(const statement_ptr & t, bool allow_ns_attr) {
        if (const auto * id = cast_stmt<identifier>(t)) {
            check_const_name(id->val);
            if (id->val == "loop" && for_depth > 0) throw std::runtime_error("TemplateAssertionError: Can't assign to special loop variable in for-loop target");
            return;
        }
        if (const auto * tl = cast_stmt<tuple_literal>(t)) {
            for (const auto & e : tl->val) check_target(e, false);
            return;
        }
        if (allow_ns_attr) {
            if (const auto * m = cast_stmt<member_expression>(t); m && !m->computed && is_type<identifier>(m->object) && is_type<identifier>(m->property)) return;
        }
        throw std::runtime_error("TemplateSyntaxError: can't assign to " + t->type());
    }

    // Jinja2 resolves filter and test names when it compiles the template: an unknown one is an error even in a branch that never runs
    void check_filter_name(const statement_ptr & f) {
        const identifier * id = cast_stmt<identifier>(f);
        if (!id) { if (const auto * c = cast_stmt<call_expression>(f)) id = cast_stmt<identifier>(c->callee); }
        if (id && !kj_filter_known(id->val)) throw std::runtime_error("TemplateAssertionError: no filter named '" + id->val + "'");
    }
    void check_test_name(const statement_ptr & f) {
        const identifier * id = cast_stmt<identifier>(f);
        if (!id) { if (const auto * c = cast_stmt<call_expression>(f)) id = cast_stmt<identifier>(c->callee); }
        if (id && !kj_test_known(id->val)) throw std::runtime_error("TemplateAssertionError: no test named '" + id->val + "'");
    }

public:
    parser(const std::vector<token> & t, const std::string & src) : tokens(t), source(src) {}

    program parse() {
        statements body;
        while (current < tokens.size()) {
            body.push_back(parse_any());
        }
        return program(std::move(body));
    }

    // NOTE: start_pos is the token index, used for error reporting
    template<typename T, typename... Args>
    std::unique_ptr<T> mk_stmt(size_t start_pos, Args&&... args) {
        auto ptr = std::make_unique<T>(std::forward<Args>(args)...);
        assert(start_pos < tokens.size());
        ptr->pos = tokens[start_pos].pos;
        return ptr;
    }

private:
    const token & peek(size_t offset = 0) const {
        if (current + offset >= tokens.size()) {
            static const token end_token{token::eof, "", 0};
            return end_token;
        }
        return tokens[current + offset];
    }

    const token & next() {
        if (current >= tokens.size()) {
            throw parser_exception("Parser Error: Unexpected EOF", source, tokens.empty() ? 0 : tokens.back().pos);
        }
        return tokens[current++];
    }

    token expect(token::type type, const std::string&  error) {
        const auto & t = peek();
        if (t.t != type) {
            throw parser_exception("Parser Error: " + error + " (Got " + t.value + ")", source, t.pos);
        }
        current++;
        return t;
    }

    void expect_identifier(const std::string & name) {
        const auto & t = peek();
        if (t.t != token::identifier || t.value != name) {
            throw parser_exception("Expected identifier: " + name, source, t.pos);
        }
        current++;
    }

    bool is(token::type type) const {
        return peek().t == type;
    }

    bool is_identifier(const std::string & name) const {
        return peek().t == token::identifier && peek().value == name;
    }

    bool is_statement(const std::vector<std::string> & names) const {
        if (peek(0).t != token::open_statement || peek(1).t != token::identifier) {
            return false;
        }
        std::string val = peek(1).value;
        return std::find(names.begin(), names.end(), val) != names.end();
    }

    statement_ptr parse_any() {
        depth_guard guard(*this);
        size_t start_pos = current;
        switch (peek().t) {
            case token::comment:
                return mk_stmt<comment_statement>(start_pos, next().value);
            case token::text:
                return mk_stmt<string_literal>(start_pos, next().value);
            case token::open_statement:
                return parse_jinja_statement();
            case token::open_expression:
                return parse_jinja_expression();
            default:
                throw std::runtime_error("Unexpected token type");
        }
    }

    statement_ptr parse_jinja_expression() {
        // Consume {{ }} tokens
        expect(token::open_expression, "Expected {");
        auto result = parse_expression_sequence();   // { a, b } is a tuple, as in Jinja2
        expect(token::close_expression, "Expected }");
        return result;
    }

    statement_ptr parse_jinja_statement() {
        // Consume {% token
        expect(token::open_statement, "Expected {%");

        if (peek().t != token::identifier) {
            throw std::runtime_error("Unknown statement");
        }

        size_t start_pos = current;
        std::string name = next().value;

        statement_ptr result;
        if (name == "set") {
            result = parse_set_statement(start_pos);

        } else if (name == "if") {
            result = parse_if_statement(start_pos);
            // expect {% endif %}
            expect(token::open_statement, "Expected {%");
            expect_identifier("endif");
            expect(token::close_statement, "Expected %}");

        } else if (name == "macro") {
            result = parse_macro_statement(start_pos);
            // expect {% endmacro %}
            expect(token::open_statement, "Expected {%");
            expect_identifier("endmacro");
            expect(token::close_statement, "Expected %}");

        } else if (name == "for") {
            result = parse_for_statement(start_pos);
            // expect {% endfor %}
            expect(token::open_statement, "Expected {%");
            expect_identifier("endfor");
            expect(token::close_statement, "Expected %}");

        } else if (name == "break" || name == "continue") {
            // Klipper's Environment has no loop-controls extension: Jinja2 raises TemplateSyntaxError for both
            throw std::runtime_error("TemplateSyntaxError: Encountered unknown tag '" + name + "'");

        } else if (name == "call") {
            statements caller_args;
            // bool has_caller_args = false;
            if (is(token::open_paren)) {
                // Optional caller arguments, e.g. {% call(user) dump_users(...) %}
                caller_args = parse_args(false); if (args_trailing_comma) throw std::runtime_error("TemplateSyntaxError: expected an argument name, got ')'");
                // has_caller_args = true;
            }
            auto callee = parse_primary_expression();
            if (!is_type<identifier>(callee)) throw std::runtime_error("Expected identifier");

            auto call_args = parse_args();
            expect(token::close_statement, "Expected %}");

            statements body;
            while (!is_statement({"endcall"})) {
                body.push_back(parse_any());
            }

            expect(token::open_statement, "Expected {%");
            expect_identifier("endcall");
            expect(token::close_statement, "Expected %}");

            auto call_expr = mk_stmt<call_expression>(start_pos, std::move(callee), std::move(call_args));
            result = mk_stmt<call_statement>(start_pos, std::move(call_expr), std::move(caller_args), std::move(body));

        } else if (name == "filter") {
            // {% filter a|b(1) %}: b(a(body)); each filter is an identifier or a call
            std::vector<statement_ptr> chain;
            while (true) {
                auto filter_node = parse_filter_node();
                check_filter_name(filter_node);
                chain.push_back(std::move(filter_node));
                if (!is(token::pipe)) break;
                ++current;   // consume |
            }
            expect(token::close_statement, "Expected %}");

            statements body;
            while (!is_statement({"endfilter"})) {
                body.push_back(parse_any());
            }

            expect(token::open_statement, "Expected {%");
            expect_identifier("endfilter");
            expect(token::close_statement, "Expected %}");
            for (size_t fi = 0; fi < chain.size(); fi++) {
                statements inner = std::move(body);
                body.clear();
                if (fi > 0) cast_stmt<filter_statement>(inner[0])->chained = true;   // every filter but the last (outermost) one
                body.push_back(mk_stmt<filter_statement>(start_pos, std::move(chain[fi]), std::move(inner)));
            }
            result = std::move(body[0]);

        } else if (name == "generation" || name == "endgeneration") {
            // Ignore generation blocks (transformers-specific)
            // See https://github.com/huggingface/transformers/pull/30650 for more information.
            result = mk_stmt<noop_statement>(start_pos);
            ++current;

        } else {
            throw std::runtime_error("Unknown statement: " + name);
        }
        return result;
    }

    statement_ptr parse_set_statement(size_t start_pos) {
        // NOTE: `set` acts as both declaration statement and assignment expression
        auto left = parse_expression_sequence();
        statement_ptr value = nullptr;
        statements body;
        if (is(token::equals) && tokens[current - 1].t == token::comma) throw std::runtime_error("TemplateSyntaxError: unexpected '='");   // {% set a, = x %}
        check_target(left, true);

        if (is(token::equals)) {
            ++current;
            value = parse_expression_sequence();
        } else {
            // parsing multiline set here
            expect(token::close_statement, "Expected %}");
            while (!is_statement({"endset"})) {
                body.push_back(parse_any());
            }
            expect(token::open_statement, "Expected {%");
            expect_identifier("endset");
        }
        expect(token::close_statement, "Expected %}");
        return mk_stmt<set_statement>(start_pos, std::move(left), std::move(value), std::move(body));
    }

    statement_ptr parse_if_statement(size_t start_pos) {
        auto test = parse_expression_sequence(false, false);   // Jinja2: parse_tuple(with_condexpr=False): `{% if a if b else c %}` is an error
        expect(token::close_statement, "Expected %}");

        statements body;
        statements alternate;

        // Keep parsing 'if' body until we reach the first {% elif %} or {% else %} or {% endif %}
        while (!is_statement({"elif", "else", "endif"})) {
            body.push_back(parse_any());
        }

        if (is_statement({"elif"})) {
            size_t pos0 = current;
            ++current; // consume {%
            ++current; // consume 'elif'
            depth_guard guard(*this);
            alternate.push_back(parse_if_statement(pos0)); // nested If
        } else if (is_statement({"else"})) {
            ++current; // consume {%
            ++current; // consume 'else'
            expect(token::close_statement, "Expected %}");

            // keep going until we hit {% endif %}
            while (!is_statement({"endif"})) {
                alternate.push_back(parse_any());
            }
        }
        return mk_stmt<if_statement>(start_pos, std::move(test), std::move(body), std::move(alternate));
    }

    statement_ptr parse_macro_statement(size_t start_pos) {
        auto name = parse_primary_expression();
        {
            const identifier * mid = cast_stmt<identifier>(name);
            if (!mid) throw std::runtime_error("TemplateSyntaxError: expected a macro name");
            check_const_name(mid->val);
        }
        auto args = parse_args(false);
        if (args_trailing_comma) throw std::runtime_error("TemplateSyntaxError: expected an argument name, got ')'");   // a macro signature has no trailing comma
        {   // the signature: names only, no duplicates, no argument without a default after one with a default
            std::vector<std::string> names;
            bool seen_default = false;
            for (const auto & a : args) {
                const identifier * id = cast_stmt<identifier>(a);
                if (const auto * kw = cast_stmt<keyword_argument_expression>(a)) { id = cast_stmt<identifier>(kw->key); seen_default = true; }
                else if (seen_default) throw std::runtime_error("TemplateSyntaxError: non-default argument follows default argument");
                if (!id) throw std::runtime_error("TemplateSyntaxError: expected a name in the macro signature");
                check_const_name(id->val);
                for (const auto & n : names) if (n == id->val) throw std::runtime_error("SyntaxError: duplicate argument '" + id->val + "' in function definition");
                names.push_back(id->val);
            }
        }
        expect(token::close_statement, "Expected %}");
        statements body;
        const size_t body_start = current;
        // Keep going until we hit {% endmacro
        while (!is_statement({"endmacro"})) {
            body.push_back(parse_any());
        }
        // Jinja2 gives a macro the names `varargs` and `kwargs` (the surplus positional and keyword arguments) only if its body mentions them
        // (Jinja2 looks for a Name node that is LOADED: an attribute `x.caller`, a keyword `f(caller=1)`, a `set` or `for` target is not one)
        bool uses_varargs = false, uses_kwargs = false, uses_caller = false;
        {
            bool in_for_target = false, in_set_target = false;
            bool watch_varargs = true, watch_kwargs = true, watch_caller = true;
            for (size_t i = body_start; i < current && i < tokens.size(); i++) {
                const token & tk = tokens[i];
                if (tk.t == token::close_statement) { in_for_target = in_set_target = false; continue; }
                if (tk.t == token::equals) { in_set_target = false; continue; }
                if (tk.t != token::identifier) continue;
                const bool after_open = i > 0 && tokens[i - 1].t == token::open_statement;
                if (after_open && tk.value == "for") { in_for_target = true; continue; }
                if (after_open && tk.value == "set") { in_set_target = true; continue; }
                if (in_for_target && tk.value == "in") { in_for_target = false; continue; }
                if (in_for_target || in_set_target) {   // a store: Jinja2's UndeclaredNameVisitor stops looking for that name from here on
                    if (tk.value == "varargs") watch_varargs = false;
                    else if (tk.value == "kwargs") watch_kwargs = false;
                    else if (tk.value == "caller") watch_caller = false;
                    continue;
                }
                if (i > body_start && tokens[i - 1].t == token::dot) continue;                       // an attribute
                if (i + 1 < tokens.size() && tokens[i + 1].t == token::equals) continue;             // a keyword argument name
                if (tk.value == "varargs" && watch_varargs) uses_varargs = true;
                else if (tk.value == "kwargs" && watch_kwargs) uses_kwargs = true;
                else if (tk.value == "caller" && watch_caller) uses_caller = true;
            }
        }
        if (uses_caller) {   // the special `caller` argument must be left out or have a default
            for (const auto & a : args) {
                if (const auto * id = cast_stmt<identifier>(a); id && id->val == "caller") {
                    throw std::runtime_error("TemplateAssertionError: When defining macros or call blocks the special \"caller\" argument must be omitted or be given a default.");
                }
            }
        }
        auto ms = mk_stmt<macro_statement>(start_pos, std::move(name), std::move(args), std::move(body));
        ms->uses_varargs = uses_varargs;
        ms->uses_kwargs = uses_kwargs;
        ms->uses_caller = uses_caller;
        return ms;
    }

    statement_ptr parse_expression_sequence(bool primary = false, bool condexpr = true) {
        size_t start_pos = current;
        statements exprs;
        auto one = [&]() { return primary ? parse_primary_expression() : condexpr ? parse_expression() : parse_logical_or_expression(); };
        exprs.push_back(one());
        bool is_tuple = is(token::comma);
        while (is(token::comma)) {
            ++current; // consume comma
            // a trailing comma ends the tuple: {a,} {% set a, = x %}
            if (is(token::close_expression) || is(token::close_statement) || is(token::equals)) break;   // `for a, in x`: Jinja2 reads `in` as a name there and then misses the keyword
            exprs.push_back(one());
        }
        return is_tuple ? mk_stmt<tuple_literal>(start_pos, std::move(exprs)) : std::move(exprs[0]);
    }

    statement_ptr parse_for_statement(size_t start_pos) {
        // e.g., `message` in `for message in messages`
        for_guard in_for(*this);   // a `loop` target here or anywhere in the body is an error
        auto loop_var = parse_expression_sequence(true); // should be an identifier/tuple
        check_target(loop_var, false);
        if (!is_identifier("in")) throw std::runtime_error("Expected 'in'");
        ++current; // consume 'in'

        // `messages` in `for message in messages`; `if test` filters the items; a conditional expression is not allowed here
        size_t iter_pos = current;
        auto iterable = parse_expression_sequence(false, false);
        if (is_identifier("if")) {
            ++current;
            iterable = mk_stmt<select_expression>(iter_pos, std::move(iterable), parse_expression());
        }
        bool recursive = false;
        if (is_identifier("recursive")) { ++current; recursive = true; }   // {% for x in tree recursive %}
        expect(token::close_statement, "Expected %}");

        statements body;
        statements alternate;

        // Keep going until we hit {% endfor or {% else
        while (!is_statement({"endfor", "else"})) {
            body.push_back(parse_any());
        }

        if (is_statement({"else"})) {
            ++current; // consume {%
            ++current; // consume 'else'
            expect(token::close_statement, "Expected %}");
            while (!is_statement({"endfor"})) {
                alternate.push_back(parse_any());
            }
        }
        auto fs = mk_stmt<for_statement>(
            start_pos,
            std::move(loop_var), std::move(iterable),
            std::move(body), std::move(alternate));
        fs->recursive = recursive;
        return fs;
    }

    statement_ptr parse_expression() {
        // Choose parse function with lowest precedence
        return parse_if_expression();
    }

    statement_ptr parse_if_expression() {
        depth_guard guard(*this);
        auto a = parse_logical_or_expression();
        // Jinja2's parse_condexpr loops on `if`: `{1 if a if b}` is `(1 if a) if b`, each without an else an Undefined when false
        while (is_identifier("if")) {
            // Ternary expression
            size_t start_pos = current;
            ++current; // consume 'if'
            auto test = parse_logical_or_expression();
            if (is_identifier("else")) {
                // Ternary expression with else
                size_t pos0 = current;
                ++current; // consume 'else'
                auto false_expr = parse_if_expression(); // recurse to support chained ternaries
                return mk_stmt<ternary_expression>(pos0, std::move(test), std::move(a), std::move(false_expr));
            }
            // Select expression on iterable
            a = mk_stmt<select_expression>(start_pos, std::move(a), std::move(test));
        }
        return a;
    }

    statement_ptr parse_logical_or_expression() {
        auto left = parse_logical_and_expression();
        while (is_identifier("or")) {
            size_t start_pos = current;
            token op = next();
            left = mk_stmt<binary_expression>(start_pos, op, std::move(left), parse_logical_and_expression());
        }
        return left;
    }

    statement_ptr parse_logical_and_expression() {
        auto left = parse_logical_negation_expression();
        while (is_identifier("and")) {
            size_t start_pos = current;
            auto op = next();
            left = mk_stmt<binary_expression>(start_pos, op, std::move(left), parse_logical_negation_expression());
        }
        return left;
    }

    statement_ptr parse_logical_negation_expression() {
        // Try parse unary operators
        if (is_identifier("not")) {
            depth_guard guard(*this);
            size_t start_pos = current;
            auto op = next();
            return mk_stmt<unary_expression>(start_pos, op, parse_logical_negation_expression());
        }
        return parse_comparison_expression();
    }

    statement_ptr parse_comparison_expression() {
        // NOTE: membership has same precedence as comparison
        // e.g., ('a' in 'apple' == 'b' in 'banana') evaluates as ('a' in 'apple' and 'apple' == 'b' and 'b' in 'banana')
        statements operands;
        std::vector<token> ops;
        operands.push_back(parse_additive_expression());
        size_t pos = current;
        while (true) {
            token op;
            if (is_identifier("not") && peek(1).t == token::identifier && peek(1).value == "in") {
                op = {token::identifier, "not in", tokens[current].pos};
                ++current; // consume 'not'
                ++current; // consume 'in'
            } else if (is_identifier("in")) {
                op = next();
            } else if (is(token::comparison_binary_operator)) {
                op = next();
            } else break;
            ops.push_back(std::move(op));
            operands.push_back(parse_additive_expression());
        }
        if (ops.empty()) {
            return std::move(operands[0]);
        }
        if (ops.size() == 1) {
            return mk_stmt<binary_expression>(pos, ops[0], std::move(operands[0]), std::move(operands[1]));
        }
        // chained comparison, e.g. 1 <= x <= 100
        return mk_stmt<comparison_chain_expression>(pos, std::move(operands), std::move(ops));
    }

    // Jinja2 levels, loosest first: + -, then ~, then * / // %, then **. So 'a' ~ 1 + 2 is ('a' ~ 1) + 2 and fails like in Python
    statement_ptr parse_additive_expression() {
        auto left = parse_concat_expression();
        while (is(token::additive_binary_operator) && peek().value != "~") {
            size_t start_pos = current;
            auto op = next();
            left = mk_stmt<binary_expression>(start_pos, op, std::move(left), parse_concat_expression());
        }
        return left;
    }

    statement_ptr parse_concat_expression() {
        auto left = parse_multiplicative_expression();
        while (is(token::additive_binary_operator) && peek().value == "~") {
            size_t start_pos = current;
            auto op = next();
            left = mk_stmt<binary_expression>(start_pos, op, std::move(left), parse_multiplicative_expression());
        }
        return left;
    }

    statement_ptr parse_multiplicative_expression() {
        auto left = parse_power_expression();
        while (is(token::multiplicative_binary_operator)) {
            size_t start_pos = current;
            auto op = next();
            left = mk_stmt<binary_expression>(start_pos, op, std::move(left), parse_power_expression());
        }
        return left;
    }

    // Jinja2's parse_pow: both operands are unary expressions with their filters and tests, and ** is LEFT-associative
    // here (2 ** 3 ** 2 is 64) and the sign belongs to the operand (-2 ** 2 is 4), unlike Python
    statement_ptr parse_power_expression() {
        auto left = parse_test_expression();
        while (is(token::power_operator)) {
            size_t start_pos = current;
            auto op = next();
            left = mk_stmt<binary_expression>(start_pos, op, std::move(left), parse_test_expression());
        }
        return left;
    }

    statement_ptr parse_test_expression() {
        return parse_filter_expression();
    }

    // Jinja2's parse_filter_expr: filters and tests are ONE loop on an operand, so `a is divisibleby n | int` is
    // `(a is divisibleby n) | int` and `x | length is odd` is `(x | length) is odd`
    statement_ptr parse_filter_expression() {
        // Filters/tests bind outside unary so -n|abs is (-n)|abs, not -(n|abs).
        auto operand = parse_unary_expression();
        while (is(token::pipe) || is_identifier("is")) {
            if (is(token::pipe)) {
                size_t start_pos = current;
                ++current; // consume pipe
                auto filter = parse_filter_node();
                check_filter_name(filter);
                operand = mk_stmt<filter_expression>(start_pos, std::move(operand), std::move(filter));
                continue;
            }
            size_t start_pos = current;
            ++current; // consume 'is'
            bool negate = false;
            if (is_identifier("not")) { ++current; negate = true; }
            auto test_id = parse_filter_node();
            if (is_type<call_expression>(test_id)) {
                // the name and its argument list are all a test takes; a `.x` or `[0]` after it ends the expression
            } else if (is(token::numeric_literal) || is(token::string_literal) || is(token::open_curly_bracket) || is(token::open_square_bracket) ||
                    (is(token::identifier) && !is_identifier("and") && !is_identifier("or") && !is_identifier("else"))) {
                size_t call_pos = current;
                statements args;
                args.push_back(parse_unary_expression());
                test_id = mk_stmt<call_expression>(call_pos, std::move(test_id), std::move(args));
            }
            check_test_name(test_id);
            operand = mk_stmt<test_expression>(start_pos, std::move(operand), negate, std::move(test_id));
        }
        return operand;
    }

    statement_ptr parse_unary_expression() {
        // a sign where an operand is expected is unary: -x, 1 + -x, x if c else -1
        if (is(token::additive_binary_operator) && peek().value != "~") {
            depth_guard guard(*this);
            size_t start_pos = current;
            auto op = next();
            return mk_stmt<unary_expression>(start_pos, op, parse_unary_expression());
        }
        return parse_call_member_expression();
    }

    statement_ptr parse_call_member_expression() {
        // Handle member expressions recursively
        auto member = parse_member_expression(parse_primary_expression());
        return is(token::open_paren)
            ? parse_call_expression(std::move(member)) // foo.x()
            : std::move(member);
    }

    // Jinja2's parse_filter / parse_test: a NAME, optionally with an argument list, and nothing after it
    // (`3|default(3)[0]` and `1|5` are TemplateSyntaxErrors there; the node types below assert on anything else)
    statement_ptr parse_filter_node() {
        if (!is(token::identifier)) throw std::runtime_error("TemplateSyntaxError: expected token 'name', got '" + peek().value + "'");
        auto node = parse_primary_expression();
        if (!is_type<identifier>(node)) throw std::runtime_error("TemplateSyntaxError: expected token 'name', got '" + peek().value + "'");
        if (is(token::open_paren)) {
            size_t start_pos = current;
            node = mk_stmt<call_expression>(start_pos, std::move(node), parse_args());
        }
        return node;
    }

    statement_ptr parse_call_expression(statement_ptr callee) {
        size_t start_pos = current;
        auto expr = mk_stmt<call_expression>(start_pos, std::move(callee), parse_args());
        auto member = parse_member_expression(std::move(expr)); // foo.x().y
        if (!is(token::open_paren)) {
            return member;
        }
        depth_guard guard(*this);
        return parse_call_expression(std::move(member)); // foo.x()()
    }

    statements parse_args(bool allow_spread = true) {
        // comma-separated arguments list
        expect(token::open_paren, "Expected (");
        statements args;
        std::vector<std::string> seen_kw;
        // Jinja2 2.11's parse_call: `*args` and `**kwargs` only come last (a `*` first, then keywords, then one `**`), a positional
        // argument cannot follow a keyword argument, and a keyword cannot follow `**`
        bool seen_star = false, seen_dstar = false, seen_kwarg = false;
        const auto bad_call = []() { return std::runtime_error("TemplateSyntaxError: invalid syntax for function call expression"); };
        bool trailing = false;
        while (!is(token::close_paren)) {
            trailing = false;
            statement_ptr arg;
            // unpacking: *expr or **expr
            const auto & t = peek();
            if (t.t == token::power_operator || (t.t == token::multiplicative_binary_operator && t.value == "*")) {
                if (!allow_spread) {
                    throw std::runtime_error("Unexpected token: " + t.value + " of type " + std::to_string(t.t));
                }
                size_t start_pos = current;
                ++current; // consume * or **
                bool is_kwargs = t.t == token::power_operator;
                if (is_kwargs ? seen_dstar : (seen_star || seen_dstar)) throw bad_call();
                (is_kwargs ? seen_dstar : seen_star) = true;
                arg = mk_stmt<spread_expression>(start_pos, parse_expression(), is_kwargs);
            } else {
                if (t.t == token::identifier && peek(1).t == token::equals) {   // `name=`: any name, `not=1` and `in=2` included (Jinja2 looks one token ahead)
                    arg = mk_stmt<identifier>(current, t.value);
                    ++current;
                } else {
                    arg = parse_expression();
                }
                if (is(token::equals)) {
                    // keyword argument
                    // e.g., func(x = 5, y = a or b)
                    size_t start_pos = current;
                    // the name must be an identifier: dict(1=2) is a TemplateSyntaxError in Jinja2 (the node constructor asserts, so check first)
                    if (!dynamic_cast<identifier *>(arg.get())) {
                        throw std::runtime_error("TemplateSyntaxError: expected token ')', got '='");
                    }
                    const std::string kwname = static_cast<identifier *>(arg.get())->val;
                    for (const std::string & seen : seen_kw) {
                        if (seen == kwname) throw std::runtime_error("SyntaxError: keyword argument repeated: " + kwname);
                    }
                    seen_kw.push_back(kwname);
                    if (seen_dstar) throw bad_call();
                    seen_kwarg = true;
                    ++current; // consume equals
                    arg = mk_stmt<keyword_argument_expression>(start_pos, std::move(arg), parse_expression());
                } else if (allow_spread && (seen_star || seen_dstar || seen_kwarg)) {
                    throw bad_call();   // a positional argument after a keyword argument or an unpacking
                }
            }
            args.push_back(std::move(arg));
            if (is(token::comma)) {
                ++current; // consume comma
                trailing = true;
            } else if (!is(token::close_paren)) {
                throw std::runtime_error("TemplateSyntaxError: expected token ',', got '" + peek().value + "'");
            }
        }
        expect(token::close_paren, "Expected )");
        args_trailing_comma = trailing;
        return args;
    }
    bool args_trailing_comma = false;   // the argument list that parse_args just read ended with a comma

    statement_ptr parse_member_expression(statement_ptr object) {
        size_t start_pos = current;
        while (is(token::dot) || is(token::open_square_bracket)) {
            auto op = next();
            bool computed = op.t == token::open_square_bracket;
            statement_ptr prop;
            if (computed) {
                prop = parse_member_expression_arguments();
                expect(token::close_square_bracket, "Expected ]");
            } else {
                // Jinja2's parse_subscript: after a dot only a name or an integer ("x.(3)", "x.'a'" and "x.[0]" are syntax errors)
                if (!is(token::identifier) && !(is(token::numeric_literal) && peek().value.find_first_of(".eE") == std::string::npos)) throw std::runtime_error("TemplateSyntaxError: expected name or number");
                prop = parse_primary_expression();
            }
            object = mk_stmt<member_expression>(start_pos, std::move(object), std::move(prop), computed);
        }
        return object;
    }

    // Jinja2's parse_subscript / parse_subscribed: `[` (item (`,` item)*) `]` where an item is an expression or a slice a:b:c with each
    // part optional. No trailing comma (`x[1,]` is an error), at most three slice parts, and a slice part cannot be followed by `:`.
    statement_ptr parse_subscribed() {
        const size_t start_pos = current;
        statement_ptr args[3];
        if (is(token::colon)) {
            ++current;
        } else {
            statement_ptr node = parse_expression();
            if (!is(token::colon)) return node;
            ++current;
            args[0] = std::move(node);
        }
        const auto at_end = [this]() { return is(token::close_square_bracket) || is(token::comma); };
        if (is(token::colon)) {
            // the stop part is empty
        } else if (!at_end()) {
            args[1] = parse_expression();
        }
        if (is(token::colon)) {
            ++current;
            if (!at_end()) args[2] = parse_expression();
        }
        return mk_stmt<slice_expression>(start_pos, std::move(args[0]), std::move(args[1]), std::move(args[2]));
    }

    statement_ptr parse_member_expression_arguments() {
        statements items;
        size_t start_pos = current;
        while (!is(token::close_square_bracket)) {
            if (!items.empty()) expect(token::comma, "TemplateSyntaxError: expected token ','");
            items.push_back(parse_subscribed());
        }
        if (items.empty()) return mk_stmt<blank_expression>(start_pos);
        if (items.size() == 1) return std::move(items[0]);
        return mk_stmt<tuple_literal>(start_pos, std::move(items));   // d[1, 2] is d[(1, 2)]
    }

    statement_ptr parse_primary_expression() {
        size_t start_pos = current;
        auto t = next();
        switch (t.t) {
            case token::numeric_literal:
                if (t.value.find_first_of(".eE") != std::string::npos) {
                    return mk_stmt<float_literal>(start_pos, std::strtod(t.value.c_str(), nullptr));   // 1e999 is inf, as in Python
                } else {
                    return mk_stmt<integer_literal>(start_pos, std::stoll(t.value));
                }
            case token::string_literal: {
                std::string val = t.value;
                while (is(token::string_literal)) {
                    val += next().value;
                }
                return mk_stmt<string_literal>(start_pos, val);
            }
            case token::identifier:
                return mk_stmt<identifier>(start_pos, t.value);
            case token::open_paren: {
                // (): empty tuple; (a): just a; (a,) and (a, b,): tuples, the last comma is optional
                statements exprs;
                bool is_tuple = false;
                if (is(token::close_paren)) {
                    is_tuple = true;
                } else {
                    exprs.push_back(parse_expression());
                    while (is(token::comma)) {
                        is_tuple = true;
                        ++current; // consume comma
                        if (is(token::close_paren)) break;
                        exprs.push_back(parse_expression());
                    }
                }
                expect(token::close_paren, "Expected )");
                return is_tuple ? mk_stmt<tuple_literal>(start_pos, std::move(exprs)) : std::move(exprs[0]);
            }
            case token::open_square_bracket: {
                statements vals;
                while (!is(token::close_square_bracket)) {
                    vals.push_back(parse_expression());
                    if (is(token::comma)) ++current;
                    else if (!is(token::close_square_bracket)) throw std::runtime_error("TemplateSyntaxError: expected token ',', got '" + peek().value + "'");
                }
                ++current;
                return mk_stmt<array_literal>(start_pos, std::move(vals));
            }
            case token::open_curly_bracket: {
                std::vector<std::pair<statement_ptr, statement_ptr>> pairs;
                while (!is(token::close_curly_bracket)) {
                    auto key = parse_expression();
                    expect(token::colon, "Expected :");
                    pairs.push_back({std::move(key), parse_expression()});
                    if (is(token::comma)) ++current;
                    else if (!is(token::close_curly_bracket)) throw std::runtime_error("TemplateSyntaxError: expected token ',', got '" + peek().value + "'");
                }
                ++current;
                return mk_stmt<object_literal>(start_pos, std::move(pairs));
            }
            default:
                throw std::runtime_error("Unexpected token: " + t.value + " of type " + std::to_string(t.t));
        }
    }
};

program parse_from_tokens(const lexer_result & lexer_res) {
    return parser(lexer_res.tokens, lexer_res.source).parse();
}

} // namespace jinja
