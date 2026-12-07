/*
 * parser.cpp - LL(1) recursive-descent parser following the course Lille
 * syntax handout.  The expression functions mirror its precedence levels.
 *
 * Student : Shlok Jain
 * Course  : CSC-4510
 *
 * Error Recovery phase: Scheme 2 FIRST/FOLLOW synchronization and
 * suppression of dependent semantic diagnostics in damaged statements.
 * Later additions: a missing or misspelled PROGRAM, RETURN, parameter mode,
 * IN or .. is inserted virtually when the next token can continue the
 * construct; a misspelled type name is skipped; routines and variables with
 * a damaged declaration stay declared, so their later uses do not produce
 * false "not declared" errors.
 * Code Generation: comparing two strings is now error 128 (lille type rules).
 * Code Generation: pragma trace(v) / debug(on) make every assignment to or
 * READ into a traced variable print "trace: V = value" (gen_trace).
 * Completed Compiler (lille handout): eof is a BOOLEAN primary; "return;" is
 * allowed in the main program and procedures; a value parameter may be
 * assigned inside a procedure but not inside a function (functions'
 * parameters are read-only); names are entered before the ';' of their
 * declaration so a following pragma trace(v) can find them.
 * Code Generation phase (bonus): PAL code is generated in the same pass.
 * As each construct is recognised and type checked, its instructions are
 * emitted through code_gen (see the "Code generation helpers" section and
 * the comments marked PAL in each grammar function). The code is always
 * generated, but compiler.cpp only writes it to a file when no lexical,
 * syntax or semantic error was found.
 * AI-assisted implementation; review and attribution per course syllabus.
 * Description of modifications (Semantic Analysis phase):
 *   Static semantic analysis is integrated into the parser.
 *     - Declarations are entered into the id_table (array of BSTs); every
 *       block, routine body and FOR loop opens a scope and closes it again,
 *       which triggers the symbol-table printout.
 *     - Identifier uses are resolved with id_table::lookup (innermost scope
 *       outward) -> "not declared" (#81).
 *     - Types are computed bottom-up through the expression functions and
 *       checked for assignments, operators, conditions, ranges, returns and
 *       procedure / function calls (parameter count, type and mode).
 *   Error cascades are suppressed: an expression whose type is unknown
 *   (because of an earlier error) is compatible with everything.
 */
#include "parser.h"
#include <algorithm>
#include <iomanip>
#include <sstream>

// Shlok Jain, CSC-4510: Scheme 2 FIRST/FOLLOW recovery and EOF safety.
using S = symbol;

namespace {
// Routines whose header had a syntax error. They stay declared so calls to
// them are not reported as undeclared, but their (possibly incomplete)
// signature is not used to check those calls.
std::set<std::string> damaged_headers;

// The token at which statement-level recovery resumed when that token is the
// one just reported as unexpected (for example "p" in "end p;" after a missing
// END LOOP). The statement starting there is a guess, so its semantic errors
// are not reported.
token* resumed_at_error = nullptr;

// Edit distance, used only to recognise a misspelled PROGRAM keyword.
size_t edit_distance(const std::string& a, const std::string& b) {
    std::vector<size_t> row(b.size() + 1);
    for (size_t j = 0; j <= b.size(); ++j) row[j] = j;
    for (size_t i = 1; i <= a.size(); ++i) {
        size_t diag = row[0];
        row[0] = i;
        for (size_t j = 1; j <= b.size(); ++j) {
            size_t up = row[j];
            row[j] = std::min({row[j] + 1, row[j - 1] + 1, diag + (a[i - 1] == b[j - 1] ? 0 : 1)});
            diag = up;
        }
    }
    return row[b.size()];
}
}
const parser::token_set parser::statement_first = {S::identifier,S::exit_sym,S::return_sym,S::read_sym,S::write_sym,S::writeln_sym,S::null_sym,S::if_sym,S::loop_sym,S::for_sym,S::while_sym};
const parser::token_set parser::statement_follow = {S::end_sym,S::elsif_sym,S::else_sym,S::end_of_program};
const parser::token_set parser::declaration_first = {S::identifier,S::procedure_sym,S::function_sym};
const parser::token_set parser::declaration_follow = {S::begin_sym,S::end_sym,S::end_of_program};
const parser::token_set parser::primary_first = {S::identifier,S::integer,S::real_num,S::strng,S::true_sym,S::false_sym,S::not_sym,S::odd_sym,S::left_paren_sym,S::eof_sym};
const parser::token_set parser::primary_follow = {S::power_sym,S::asterisk_sym,S::slash_sym,S::and_sym,S::plus_sym,S::minus_sym,S::or_sym,S::ampersand_sym,S::greater_than_sym,S::less_than_sym,S::equals_sym,S::not_equals_sym,S::less_or_equal_sym,S::greater_or_equal_sym,S::in_sym,S::range_sym,S::comma_sym,S::right_paren_sym,S::semicolon_sym,S::then_sym,S::loop_sym,S::end_sym,S::elsif_sym,S::else_sym,S::end_of_program};

parser::parser(scanner* s, error_handler* e, id_table* table, code_gen* code)
	: scan(s), errors(e), current(nullptr), ids(table), gen(code) {
	advance();
}

/* ======================================================================
 *  Code generation helpers (PAL)
 *
 *  Run-time model:
 *    - Every routine (and the main program) has a frame on the PAL stack.
 *      Frame level = nesting depth: main program 1, a routine declared in it
 *      2, and so on. FOR loops do not get a frame; their counter lives in the
 *      frame of the routine that contains the loop.
 *    - Inside a frame, parameters come first (displacement 0, 1, ...), then
 *      the declared variables, then FOR-loop slots.
 *    - An identifier at frame level V used inside code at frame level C is
 *      reached with level difference C - V, e.g. LDV C-V D.
 *    - A REF parameter's cell holds the ADDRESS of the actual variable, so it
 *      is read with LDV + LDI and written with LDV + STI.
 *    - Constants take no storage: their value is put straight into the code.
 * ====================================================================== */

namespace {
// A loop's list of pending EXIT jumps exists exactly while the loop is parsed,
// even if a syntax error abandons the loop half way.
struct loop_guard {
	std::vector<std::vector<int>>& exits;
	explicit loop_guard(std::vector<std::vector<int>>& e) : exits(e) { exits.emplace_back(); }
	~loop_guard() { exits.pop_back(); }
};
// Same idea for a routine's frame.
template <typename T> struct frame_guard {
	std::vector<T>& frames;
	explicit frame_guard(std::vector<T>& f) : frames(f) { frames.emplace_back(); }
	~frame_guard() { frames.pop_back(); }
};

// Constant values are read back from their PAL text. A constant whose
// declaration had an error may hold text that is not a number; the program is
// not written out in that case, so 0 is a safe stand-in (and no exception).
int int_value(const std::string& text) {
	try { return std::stoi(text); } catch (...) { return 0; }
}
double real_value(const std::string& text) {
	try { return std::stod(text); } catch (...) { return 0.0; }
}

std::string real_text(double value) {
	std::ostringstream text;
	text << std::setprecision(9) << value;
	return text.str();
}
}

// A new cell in the frame currently being compiled.
int parser::allocate() {
	if (frames.empty()) return 0;
	return frames.back().next_offset++;
}

// Push the VALUE of a constant, variable or parameter.
void parser::gen_load(const string& name, lille_type type, lille_kind kind) {
	if (kind.is_kind(lille_kind::constant)) {
		// Constants are not stored; their value goes straight into the code.
		const string value = ids->pal_value(name);
		switch (type.get_type()) {
		case lille_type::type_integer: gen->emit("LCI", 0, int_value(value), "Constant " + name + "."); break;
		case lille_type::type_real: gen->emit_real(real_value(value), "Constant " + name + "."); break;
		case lille_type::type_string: gen->emit_string(value, "Constant " + name + "."); break;
		case lille_type::type_boolean:
			gen->emit_opr(value == "TRUE" ? code_gen::op_true : code_gen::op_false, "Constant " + name + ".");
			break;
		default: break;
		}
		return;
	}
	int level = 0, offset = 0;
	ids->location(name, level, offset);
	if (kind.is_kind(lille_kind::ref_param)) {
		gen->emit("LDV", frame_level() - level, offset, "Load address held by REF parameter " + name + ".");
		gen->emit("LDI", 0, 0, "Load the value at that address.");
	} else {
		gen->emit("LDV", frame_level() - level, offset, "Load " + name + ".");
	}
}

// Push the ADDRESS of a variable (actual for a REF formal).
void parser::gen_address(const string& name, lille_kind kind) {
	int level = 0, offset = 0;
	ids->location(name, level, offset);
	if (kind.is_kind(lille_kind::ref_param))   // already holds an address: pass it on
		gen->emit("LDV", frame_level() - level, offset, "Pass on the address in REF parameter " + name + ".");
	else
		gen->emit("LDA", frame_level() - level, offset, "Load address of " + name + ".");
}

// The value to store is on top of the stack.
void parser::gen_store(const string& name, lille_type type, lille_kind kind, lille_type::lille_ty value_type) {
	gen_convert(value_type, type.get_type());
	int level = 0, offset = 0;
	ids->location(name, level, offset);
	if (kind.is_kind(lille_kind::ref_param)) {
		gen->emit("LDV", frame_level() - level, offset, "Address held by REF parameter " + name + ".");
		gen->emit("STI", 0, 0, "Store into " + name + " through its address.");
	} else {
		gen->emit("STO", frame_level() - level, offset, "Store into " + name + ".");
	}
	gen_trace(name, type, kind);
}

// READ into an integer or real variable. RDI/RDR need a level and
// displacement, so a REF parameter is read into a scratch cell first and then
// copied through its address.
void parser::gen_read(const string& name, lille_type type, lille_kind kind) {
	const string op = type.is_type(lille_type::type_real) ? "RDR" : "RDI";
	int level = 0, offset = 0;
	ids->location(name, level, offset);
	if (kind.is_kind(lille_kind::ref_param)) {
		if (frames.back().scratch < 0) frames.back().scratch = allocate();
		const int scratch = frames.back().scratch;
		gen->emit(op, 0, scratch, "Read into a scratch cell.");
		gen->emit("LDV", 0, scratch, "Load the value read.");
		gen->emit("LDV", frame_level() - level, offset, "Address held by REF parameter " + name + ".");
		gen->emit("STI", 0, 0, "Store into " + name + " through its address.");
	} else {
		gen->emit(op, frame_level() - level, offset, "Read " + name + ".");
	}
	gen_trace(name, type, kind);
}

// Pragma trace(v) (lille handout, pragmas): "generate code which will print
// out the name and value of the variable v every time it is modified".
// The scanner records the pragma in the symbol table when it reads it, so the
// flag is checked at each assignment or READ as it is compiled: code after
// trace(v) is traced, code after untrace(v) is not.
// PAL's write (OPR 20) cannot print a boolean, so a boolean is shown as TRUE or
// FALSE with a JIF.
void parser::gen_trace(const string& name, lille_type type, lille_kind kind) {
	if (!ids->is_traced(name)) return;
	gen->emit_string("trace: " + name + " = ", "TRACE: name of the variable.");
	gen->emit_opr(code_gen::op_write, "TRACE: write it.");
	gen_load(name, type, kind);
	if (type.is_type(lille_type::type_boolean)) {
		const int is_false = gen->emit("JIF", 0, 0, "TRACE: false?");
		gen->emit_opr(code_gen::op_drop, "Drop the value.");
		gen->emit_string("TRUE", "TRACE: TRUE.");
		const int done = gen->emit("JMP", 0, 0, "TRACE: skip FALSE.");
		gen->patch(is_false, gen->next_address());
		gen->emit_opr(code_gen::op_drop, "Drop the value.");
		gen->emit_string("FALSE", "TRACE: FALSE.");
		gen->patch(done, gen->next_address());
	}
	gen->emit_opr(code_gen::op_write, "TRACE: write the value.");
	gen->emit_opr(code_gen::op_newline, "TRACE: end the line.");
}

// MST L 0. L is the level difference between the call and the routine's
// DECLARATION (its body runs one level deeper), so the new frame gets the
// right static link.
void parser::gen_mark(const string& routine) {
	int body_level = 0, entry = 0;
	ids->location(routine, body_level, entry);
	gen->emit("MST", frame_level() - (body_level - 1), 0, "Mark stack for call to " + routine + ".");
}

void parser::gen_call(const string& routine, int actuals) {
	int body_level = 0, entry = 0;
	ids->location(routine, body_level, entry);
	gen->emit("CAL", actuals, entry, "Call " + routine + ".");
}

// Lille lets an integer be used where a real is expected; PAL needs both to be
// real, so the integer is converted.
void parser::gen_convert(lille_type::lille_ty from, lille_type::lille_ty to) {
	if (from == lille_type::type_integer && to == lille_type::type_real)
		gen->emit_opr(code_gen::op_int2real, "Convert integer to real.");
}

// PAL arithmetic and comparisons need operands of exactly the same type.
// If one side is real and the other integer, convert the integer side.
void parser::gen_numeric_operands(lille_type::lille_ty lhs, lille_type::lille_ty rhs) {
	if (lhs == lille_type::type_integer && rhs == lille_type::type_real) {
		gen->emit_opr(code_gen::op_swap, "Bring the left (integer) operand to the top.");
		gen->emit_opr(code_gen::op_int2real, "Convert it to real.");
		gen->emit_opr(code_gen::op_swap, "Put it back.");
	} else if (lhs == lille_type::type_real && rhs == lille_type::type_integer) {
		gen->emit_opr(code_gen::op_int2real, "Convert the right operand to real.");
	}
}

void parser::gen_literal(token* tok) {
	switch (tok->get_sym()) {
	case symbol::integer: gen->emit("LCI", 0, tok->get_integer_value(), "Load integer value."); break;
	case symbol::real_num: gen->emit_real(tok->get_real_value(), "Load real value."); break;
	case symbol::strng: gen->emit_string(tok->get_string_value(), "Load string value."); break;
	case symbol::true_sym: gen->emit_opr(code_gen::op_true, "Load TRUE."); break;
	case symbol::false_sym: gen->emit_opr(code_gen::op_false, "Load FALSE."); break;
	default: break;
	}
}

// x ** e with an exponent that may be negative. Stack on entry: x, e.
//          OPR 23 ; LCI 0 ; OPR 12          (e < 0 ?)
//          JIF positive ; drop
//          OPR 2 ; OPR 7                    (x ** -e)
//          load 1 ; swap ; OPR 6 ; JMP done (1 / (x ** -e))
// positive: drop ; OPR 7
// done:
// For an integer base this is integer division, like any Lille integer "/".
void parser::gen_power(lille_type::lille_ty base) {
	gen->emit_opr(code_gen::op_dup, "Copy the exponent.");
	gen->emit("LCI", 0, 0, "Load 0.");
	gen->emit_opr(code_gen::op_lt, "Is the exponent negative?");
	const int positive = gen->emit("JIF", 0, 0, "No: ordinary power.");
	gen->emit_opr(code_gen::op_drop, "Drop the test.");
	gen->emit_opr(code_gen::op_negate, "Make the exponent positive.");
	gen->emit_opr(code_gen::op_power, "Exponentiation.");
	if (base == lille_type::type_real) gen->emit_real(1.0, "Load 1.0.");
	else gen->emit("LCI", 0, 1, "Load 1.");
	gen->emit_opr(code_gen::op_swap, "1 below the power.");
	gen->emit_opr(code_gen::op_div, "1 / (x ** -e).");
	const int done = gen->emit("JMP", 0, 0, "Skip the ordinary power.");
	gen->patch(positive, gen->next_address());
	gen->emit_opr(code_gen::op_drop, "Drop the test.");
	gen->emit_opr(code_gen::op_power, "Exponentiation.");
	gen->patch(done, gen->next_address());
}

// ODD n. PAL's OPR 9 tests n % 2 == 1, which is false for every negative n.
// So first reduce n to its remainder r = n - (n / 2) * 2 (-1, 0 or 1) and
// square it (0 or 1): r * r is odd exactly when n is odd.
void parser::gen_odd() {
	gen->emit_opr(code_gen::op_dup, "ODD: copy n.");
	gen->emit("LCI", 0, 2, "Load 2.");
	gen->emit_opr(code_gen::op_div, "n / 2.");
	gen->emit("LCI", 0, 2, "Load 2.");
	gen->emit_opr(code_gen::op_mul, "(n / 2) * 2.");
	gen->emit_opr(code_gen::op_sub, "Remainder r = n - (n / 2) * 2.");
	gen->emit_opr(code_gen::op_dup, "Copy r.");
	gen->emit_opr(code_gen::op_mul, "r * r is 0 or 1.");
	gen->emit_opr(code_gen::op_odd, "ODD.");
}

// Every EXIT of the innermost loop jumps to the next instruction.
void parser::patch_loop_exits() {
	if (loop_exits.empty()) return;
	for (int jump : loop_exits.back()) gen->patch(jump, gen->next_address());
	loop_exits.back().clear();
}

/* ======================================================================
 *  Semantic helper routines
 * ====================================================================== */

// Report a semantic error at the given token (line/position come from the token).
void parser::semantic_error(token* tok, int code) {
    if (defer_semantics) deferred_semantics.emplace_back(tok, code);
    else errors->flag_semantic(tok, code);
}

// Only commit semantic diagnostics for a simple statement when its syntax
// supplied enough valid information. Later statements start a fresh buffer.
void parser::parse_checked_simple_statement() {
    unsigned before = syntax_count;
    const bool suspect = (current == resumed_at_error);
    resumed_at_error = nullptr;
    deferred_semantics.clear();
    defer_semantics = true;
    unsigned after_body = before;
    bool complete = false;
    try {
        parse_simple_statement();
        after_body = syntax_count;
        // A missing ';' right before END, ELSIF, ELSE or EOF (FOLLOW of the
        // statement list) does not make the statement itself doubtful, so its
        // semantic errors are still reported (the handout's own example
        // "begin a := 3 end;" must report the undeclared a).
        complete = !have(S::semicolon_sym) && statement_follow.count(current->get_sym());
        expect(S::semicolon_sym);
    } catch (...) {
        defer_semantics = false;
        deferred_semantics.clear();
        throw;
    }
    defer_semantics = false;
    const bool trusted = after_body == before && (syntax_count == before || complete);
    if (trusted && !suspect)
        for (const auto& diagnostic : deferred_semantics) errors->flag_semantic(diagnostic.first, diagnostic.second);
    deferred_semantics.clear();
}

// Can an identifier of this kind be modified (assignment target, READ target,
// or actual for a REF formal)? Variables and REF parameters always can. A VALUE
// parameter can inside a procedure (lille dynamic semantics (z)) but not inside
// a function, whose parameters are read-only (lille dynamic semantics (r)).
bool parser::modifiable(lille_kind kind) const {
	if (kind.is_kind(lille_kind::variable) || kind.is_kind(lille_kind::ref_param)) return true;
	const bool in_function = !return_types.empty() && return_types.back() != lille_type::type_unknown;
	return kind.is_kind(lille_kind::value_param) && !in_function;
}

// Type of a literal token.
lille_type::lille_ty parser::token_type(token* tok) const {
	switch (tok->get_sym()) {
	case symbol::integer: return lille_type::type_integer;
	case symbol::real_num: return lille_type::type_real;
	case symbol::strng: return lille_type::type_string;
	case symbol::true_sym: case symbol::false_sym: return lille_type::type_boolean;
	default: return lille_type::type_unknown;
	}
}

// Assignment compatibility: identical types, or an integer stored in a real.
// An unknown type (result of an earlier error) is compatible with anything so
// that one mistake does not trigger a chain of follow-on errors.
bool parser::compatible(lille_type::lille_ty lhs, lille_type::lille_ty rhs) const {
	if (lhs == lille_type::type_unknown || rhs == lille_type::type_unknown) return true;
	return lhs == rhs || (lhs == lille_type::type_real && rhs == lille_type::type_integer);
}

bool parser::is_numeric(lille_type::lille_ty t) const {
	return t == lille_type::type_integer || t == lille_type::type_real;
}

// Result type of an arithmetic operator.  Both operands must be numeric (#116);
// integer op real yields real.
lille_type::lille_ty parser::arithmetic_result(token* op, lille_type::lille_ty l, lille_type::lille_ty r) {
	if (l == lille_type::type_unknown || r == lille_type::type_unknown) return lille_type::type_unknown;
	if (!is_numeric(l) || !is_numeric(r)) { semantic_error(op, 116); return lille_type::type_unknown; }
	return (l == lille_type::type_real || r == lille_type::type_real) ? lille_type::type_real : lille_type::type_integer;
}

// The expression just parsed must be BOOLEAN (conditions of if/elsif/while/exit when).
// 'where' is the first token of that expression so the error points at it.
void parser::require_boolean(token* where) {
	if (last_expr_type != lille_type::type_boolean && last_expr_type != lille_type::type_unknown)
		semantic_error(where, 103);
}

// Compare the actual parameters of a call with the callee's declared signature:
// count (#97), type (#98) and kind - a REF formal needs a variable actual (#99).
void parser::check_call(token* name, const actual_params& actuals) {
	// A routine whose header was damaged has no reliable signature to check against.
	if (damaged_headers.count(name->get_identifier_value())) return;
	vector<lille_type::lille_ty> expected; vector<lille_kind::lille_knd> modes;
	ids->signature(name->get_identifier_value(), expected, modes);
	if (expected.size() != actuals.types.size()) { semantic_error(name, 97); return; }
	for (size_t i = 0; i < expected.size(); ++i) {
		if (!compatible(expected[i], actuals.types[i])) semantic_error(name, 98);
		if (modes[i] == lille_kind::ref_param) {
			// A reference parameter must receive exactly the same type and an assignable variable.
			if (expected[i] != actuals.types[i] && actuals.types[i] != lille_type::type_unknown) semantic_error(name, 98);
			if (!actuals.lvalues[i] && actuals.types[i] != lille_type::type_unknown) semantic_error(name, 99);
		}
	}
}

/* ======================================================================
 *  Scanner interface helpers
 * ====================================================================== */

bool parser::have(symbol::symbol_type s) const { return scan->have(s); }

void parser::advance() {
    if (current && have(S::end_of_program)) return;
    // The scanner has already diagnosed Nul tokens from unrecognized input.
    // Keep looking for a grammar token so recovery starts at that token.
    do {
        current = scan->get_token();
    } while (current->get_sym() == S::nul);
}

void parser::syntax_error(const string& expected) {
    // A synchronization token may be seen by several callers; report it once.
    if (last_syntax_token == current) return;
    last_syntax_token = current;
    ++syntax_count;
    errors->flag(current, 124, expected + "; found " + current->get_symbol()->symtostr());
}

bool parser::test_and_skip(const token_set& first, const token_set& follow, const string& expected, bool report) {
    if (first.count(current->get_sym())) return true;
    if (report) syntax_error(expected);
    while (!have(S::end_of_program) && !first.count(current->get_sym()) && !follow.count(current->get_sym())) advance();
    // Do not consume FOLLOW: the enclosing production owns that token.
    return first.count(current->get_sym()) != 0;
}

void parser::expect(symbol::symbol_type s) {
    if (have(s)) { advance(); return; }
    syntax_error("expected " + symbol(s).symtostr());
    // Missing semicolon: preserve the next declaration/statement or block delimiter.
    if (s == S::semicolon_sym) {
        token_set follow = statement_first;
        follow.insert(statement_follow.begin(), statement_follow.end());
        follow.insert(declaration_first.begin(), declaration_first.end());
        follow.insert(declaration_follow.begin(), declaration_follow.end());
        if (test_and_skip({s}, follow, "expected semicolon", false)) advance();
        return;
    }
    // A missing punctuation/keyword may be inserted virtually only when
    // the lookahead belongs to a plausible continuation of this production.
    token_set follow;
    switch (s) {
    case S::then_sym: follow = statement_first; break;
    case S::right_paren_sym: follow = primary_follow; follow.insert(S::is_sym); follow.insert(S::return_sym); break;
    case S::colon_sym: follow = {S::constant_sym,S::integer_sym,S::real_sym,S::string_sym,S::boolean_sym,S::value_sym,S::ref_sym}; break;
    // Missing IS after a header: a declaration or BEGIN starts the block.
    case S::is_sym: follow = declaration_first; follow.insert(S::begin_sym); break;
    // Missing IN or .. in a FOR header: the range (FIRST(simple-expression)) follows.
    case S::in_sym: follow = primary_first; follow.insert(S::plus_sym); follow.insert(S::minus_sym); follow.insert(S::reverse_sym); break;
    case S::range_sym: follow = primary_first; follow.insert(S::plus_sym); follow.insert(S::minus_sym); break;
    default: throw abandon_construct{};
    }
    follow.erase(s);
    if (test_and_skip({s}, follow, "expected terminal", false)) advance();
    else if (!follow.count(current->get_sym())) throw abandon_construct{};
}

void parser::restore_context(int scope, size_t routine_depth, int loops) {
    while (ids->scope_level() > scope) ids->exit_scope(false);
    return_types.resize(routine_depth);
    function_has_return.resize(routine_depth);
    loop_depth = loops;
    pending_parameters.clear();
    parsing_function_params = false;
    want_address = false;
}

bool parser::is_type_start() const {
	return have(symbol::integer_sym) || have(symbol::real_sym) || have(symbol::string_sym) || have(symbol::boolean_sym);
}

bool parser::is_statement_start() const {
	return have(symbol::identifier) || have(symbol::exit_sym) || have(symbol::return_sym) ||
		have(symbol::read_sym) || have(symbol::write_sym) || have(symbol::writeln_sym) ||
		have(symbol::null_sym) || have(symbol::if_sym) || have(symbol::loop_sym) ||
		have(symbol::for_sym) || have(symbol::while_sym);
}

/* ======================================================================
 *  Program and blocks
 * ====================================================================== */

// program ::= PROGRAM id IS block ;
// Scope level 0 holds the predefined library functions and the program name;
// the program's own declarations live in scope level 1 (opened by parse_block).
void parser::parse_program() {
	try {
	ids->enter_scope();                 // scope level 0
	ids->declare_builtins();
	if (have(symbol::program_sym)) advance();
	else {
		syntax_error("expected " + symbol(S::program_sym).symtostr());
		// FIRST(program) is PROGRAM. An identifier close to "PROGRAM" (such as
		// PROGAM) is the misspelled keyword and is skipped; any other identifier
		// is taken to be the program name, so the rest of the header still parses.
		if (have(S::identifier) && edit_distance(current->get_identifier_value(), "PROGRAM") <= 2) advance();
	}
	token* program_name = current;
	expect(symbol::identifier);
	ids->insert(program_name->get_identifier_value(), lille_type(lille_type::type_prog), lille_kind(lille_kind::unknown), program_name->get_line_number(), program_name->get_pos_on_line());
	expect(symbol::is_sym);
	parse_block(program_name);
	gen->emit("JMP", 0, 0, "Halt program.");      // PAL: JMP 0 0 is the only normal way to stop
	expect(symbol::semicolon_sym);
	expect(symbol::end_of_program);
	ids->exit_scope();                  // leave scope level 0 (final table printout)
    } catch (const abandon_construct&) {
        restore_context(-1, 0, 0);
    }
}

// block ::= { declaration } BEGIN statement-list END [ id ]
// A new scope level is opened for the block; the routine's formal parameters
// (collected by parse_parameter) are inserted first, so they are local to it.
void parser::parse_block(token* block_name) {
	ids->enter_scope();
	// PAL: a block is a new frame. Its parameters were pushed by the caller and
	// occupy displacements 0 .. n-1; CAL makes the frame start at the first one.
	frame_guard<frame> new_frame(frames);
	const int parameters = static_cast<int>(pending_parameters.size());
	for (const auto& p : pending_parameters) {
		if (!ids->insert(p.name, lille_type(p.type), lille_kind(p.mode), p.tok->get_line_number(), p.tok->get_pos_on_line()))
			semantic_error(p.tok, 82);                    // duplicate parameter name
		ids->set_location(p.name, frame_level(), allocate());
	}
	pending_parameters.clear();
	const string block = block_name->get_sym() == S::identifier ? block_name->get_identifier_value() : "block";
	// PAL: reserve the local variables (size patched at the end of the block,
	// when every variable and FOR slot is known), then jump over the code of
	// any nested routines to this block's statements.
	const int reserve = gen->emit("INC", 0, 0, "Reserve space for the local variables of " + block + ".");
	const int skip = gen->emit("JMP", 0, 0, "Jump over nested routines to the statements of " + block + ".");
	// FIRST(declaration) = { identifier, procedure, function }; BEGIN is the
	// FOLLOW of declarations and therefore selects the end of this repetition.
    while (!have(S::begin_sym) && !have(S::end_of_program) && !have(S::end_sym)) {
        if (!test_and_skip(declaration_first, declaration_follow, "expected declaration or BEGIN")) break;
        token* before = current;
        int scope = ids->scope_level(); size_t depth = return_types.size(); int loops = loop_depth;
        try { parse_declaration(); }
        catch (const abandon_construct&) {
            restore_context(scope, depth, loops);
            if (current == before) advance();
            auto follow = declaration_follow; follow.insert(S::semicolon_sym);
            test_and_skip(declaration_first, follow, "expected declaration", false);
            if (have(S::semicolon_sym)) advance();
        }
    }
	gen->patch(skip, gen->next_address());   // PAL: the statements start here
	expect(symbol::begin_sym);
	parse_statement_list();
	expect(symbol::end_sym);
	if (have(symbol::identifier)) {   // optional closing name must equal the block's name (#107)
		if (current->get_identifier_value() != block_name->get_identifier_value()) semantic_error(current, 107);
		advance();
	}
	gen->patch(reserve, frames.back().next_offset - parameters);   // PAL: locals = frame size - parameters
	ids->exit_scope();               // prints the symbol table, then drops this scope
}

/* ======================================================================
 *  Declarations
 * ====================================================================== */

void parser::parse_declaration() {
	if (have(symbol::procedure_sym) || have(symbol::function_sym)) {
		bool function = have(symbol::function_sym);
		advance();
		token* routine = current;
		expect(symbol::identifier);
		lille_type::lille_ty result = function ? lille_type::type_unknown : lille_type::type_proc;
		const unsigned before_header = syntax_count;
		formal_types.clear(); formal_modes.clear(); pending_parameters.clear();
		parsing_function_params = function;
		if (have(symbol::left_paren_sym)) {
			advance();
			parse_parameter_list();
			expect(symbol::right_paren_sym);
		}
		parsing_function_params = false;
		if (function) {
			if (have(symbol::return_sym)) {
				advance();
				parse_type();
				result = declared_type;
			} else {
				// Missing RETURN: if the result type follows, insert RETURN virtually;
				// otherwise the result type is unknown and IS is handled below.
				syntax_error("expected " + symbol(S::return_sym).symtostr());
				if (is_type_start()) { parse_type(); result = declared_type; }
				else result = lille_type::type_unknown;
			}
		}
		const bool header_ok_before_is = syntax_count == before_header;
		expect(symbol::is_sym);

		// A valid header is visible during the body so recursion can resolve
		// the routine and check its signature.
		const string name = routine->get_identifier_value();
		const int enclosing_scope = ids->scope_level();
		// A missing IS alone does not invalidate an otherwise complete header.
		const bool valid_header = header_ok_before_is;
		// The routine is declared even when its header was damaged, so later
		// calls are not reported as undeclared; such calls are not checked.
		const bool inserted =
			ids->insert(name, lille_type(function ? lille_type::type_func : lille_type::type_proc),
			            lille_kind(lille_kind::unknown), routine->get_line_number(), routine->get_pos_on_line());
		if (valid_header && !inserted) semantic_error(routine, 82);
		if (inserted) {
			if (!valid_header) damaged_headers.insert(name);
			if (function) ids->set_return_type(name, result);
			ids->set_signature(name, formal_types, formal_modes);
			// PAL: the routine's body runs one frame level deeper, and its code
			// starts at the next instruction (the INC emitted by parse_block).
			// Known before the body is compiled, so recursive calls work.
			ids->set_location(name, frame_level() + 1, gen->next_address());
		}

		// type_unknown marks a procedure; a function whose result type was lost
		// is marked type_func so its RETURN values are accepted without checks.
		return_types.push_back(!function ? lille_type::type_unknown
		                       : result == lille_type::type_unknown ? lille_type::type_func : result);
		function_has_return.push_back(false);
		try {
			parse_block(routine);
		} catch (const abandon_construct&) {
			// Discard interrupted body scopes before removing the routine
			// from its enclosing scope. A duplicate still belongs to the
			// original declaration and must not be removed.
			while (ids->scope_level() > enclosing_scope) ids->exit_scope(false);
			if (inserted) ids->remove_from_current_scope(name);
			throw;
		}
		// PAL: a procedure returns when it reaches its end. A function must leave
		// through RETURN; if it reaches its end, stop with a clear message.
		if (function) {
			gen->emit_string("Run-time error: function " + name + " ended without RETURN.", "Function fell off its end.");
			gen->emit_opr(code_gen::op_write, "Write the message.");
			gen->emit_opr(code_gen::op_newline, "End the line.");
			gen->emit("SIG", 0, 2, "Signal 2: no return in function.");
			gen->emit("JMP", 0, 0, "Halt program.");
		} else {
			gen->emit_opr(code_gen::op_proc_return, "Return from procedure " + name + ".");
		}
		bool has_return = function_has_return.back();
		function_has_return.pop_back();
		return_types.pop_back();
		if (valid_header && function && !has_return) semantic_error(routine, 109);
		expect(symbol::semicolon_sym);
		return;
	}
	// Variable / constant declaration: id-list : [CONSTANT] type [:= literal] ;
	const unsigned before = syntax_count;
	parse_identifier_list();
	expect(symbol::colon_sym);
	const bool is_constant = have(symbol::constant_sym);
	if (is_constant) advance();
	parse_type();

	token* literal = nullptr;
	bool invalid_sign = false;
	bool negative_literal = false;
	string value;
	token* initializer = current;
	if (have(symbol::becomes_sym)) {
		advance();
		const bool has_sign = have(symbol::plus_sym) || have(symbol::minus_sym);
		const bool negative = have(symbol::minus_sym);
		negative_literal = negative;
		if (has_sign) advance();

		literal = current;
		switch (literal->get_sym()) {
		case symbol::integer: value = to_string(literal->get_integer_value()); break;
		case symbol::real_num: value = to_string(literal->get_real_value()); break;
		case symbol::strng: value = literal->get_string_value(); break;
		case symbol::true_sym: value = "TRUE"; break;
		case symbol::false_sym: value = "FALSE"; break;
		default:
			syntax_error("expected a number, string, or boolean constant");
			throw abandon_construct{};
		}
		invalid_sign = has_sign && !is_numeric(token_type(literal));
		if (negative) value = "-" + value;
		advance();
	}

	token* terminator = current;
	// Names are kept even if the declaration was damaged or its type was lost:
	// an unknown type is compatible with everything, so later uses produce no
	// misleading "not declared" or type errors.
	//
	// They are entered BEFORE the ';' is consumed: consuming it makes the
	// scanner read the next token, and if that is a pragma such as trace(x),
	// x must already be in the symbol table. A duplicate keeps the original entry.
	// PAL operand text for a constant's value ('value' above is rounded to six
	// decimals for the symbol-table printout, so a real is formatted again).
	string pal_value = value;
	if (literal && literal->get_sym() == symbol::real_num)
		pal_value = (negative_literal ? "-" : "") + real_text(literal->get_real_value());
	for (token* name : declared_tokens) {
		if (!ids->insert(name->get_identifier_value(), lille_type(declared_type),
		                 lille_kind(is_constant ? lille_kind::constant : lille_kind::variable),
		                 name->get_line_number(), name->get_pos_on_line())) {
			semantic_error(name, 82);
			continue;
		}
		if (literal && is_constant) {
			ids->set_value(name->get_identifier_value(), value);
			ids->set_pal_value(name->get_identifier_value(), pal_value);   // PAL: folded into the code
		}
		// PAL: a variable gets the next cell of the current frame.
		if (!is_constant) ids->set_location(name->get_identifier_value(), frame_level(), allocate());
	}
	expect(symbol::semicolon_sym);
	// A damaged declaration's value checks would rest on missing information.
	if (syntax_count != before) return;

	if (literal) {
		if (!is_constant) semantic_error(initializer, 126);
		else if (invalid_sign || !compatible(declared_type, token_type(literal)))
			semantic_error(literal, 111);
	} else if (is_constant) {
		semantic_error(terminator, 110);
	}
}

void parser::parse_identifier_list() {
	declared_tokens.clear();
	if (!have(symbol::identifier)) { syntax_error("expected identifier"); throw abandon_construct{}; }
	declared_tokens.push_back(current);
	advance();
	while (have(symbol::comma_sym)) { advance(); if (!have(symbol::identifier)) { syntax_error("expected identifier"); throw abandon_construct{}; } declared_tokens.push_back(current); advance(); }
}

void parser::parse_type() {
	// An identifier where a type belongs is almost always a misspelled type name
	// (for example INTEGR): report it, skip it and continue with an unknown type.
	if (have(S::identifier)) {
		syntax_error("expected a Lille type");
		advance();
		declared_type = lille_type::type_unknown;
		return;
	}
	if (!test_and_skip({S::integer_sym, S::real_sym, S::string_sym, S::boolean_sym},
        {S::becomes_sym, S::semicolon_sym, S::right_paren_sym, S::is_sym, S::begin_sym, S::end_sym, S::identifier, S::procedure_sym, S::function_sym},
        "expected a Lille type")) {
        // Stopped at a FOLLOW token (or EOF): the type is missing. Leave that
        // token for the caller and continue with an unknown type.
        declared_type = lille_type::type_unknown;
        return;
    }
	switch (current->get_sym()) {
	case symbol::integer_sym: declared_type = lille_type::type_integer; break;
	case symbol::real_sym: declared_type = lille_type::type_real; break;
	case symbol::string_sym: declared_type = lille_type::type_string; break;
	case symbol::boolean_sym: declared_type = lille_type::type_boolean; break;
	default: declared_type = lille_type::type_unknown;
	}
	advance();
}

void parser::parse_parameter_list() {
	parse_parameter();
	while (have(symbol::semicolon_sym)) { advance(); parse_parameter(); }
}

// parameter ::= id-list : (VALUE | REF) type
// Records each formal's type and mode for the routine's signature and queues it
// for insertion into the routine's scope.  Functions may only have VALUE parameters (#123).
void parser::parse_parameter() {
	parse_identifier_list();
	expect(symbol::colon_sym);
	lille_kind::lille_knd mode = lille_kind::value_param;
	token* mode_token = current;
	if (have(symbol::value_sym) || have(symbol::ref_sym)) {
		mode = have(symbol::ref_sym) ? lille_kind::ref_param : lille_kind::value_param;
		advance();
	} else {
		syntax_error("expected value or ref parameter mode");
		// Only the mode is missing when a type follows: assume VALUE and go on.
		if (!is_type_start()) throw abandon_construct{};
	}
	if (parsing_function_params && mode == lille_kind::ref_param) semantic_error(mode_token, 123);
	parse_type();
	for (token* name : declared_tokens) {
		formal_types.push_back(declared_type); formal_modes.push_back(mode);
		pending_parameters.push_back({name->get_identifier_value(), declared_type, mode, name});
	}
}

/* ======================================================================
 *  Statements
 * ====================================================================== */

void parser::parse_statement_list() {
    // FIRST resumes this list; END/ELSIF/ELSE belong to its caller.
    if (!test_and_skip(statement_first, statement_follow, "expected a statement")) return;
    while (!statement_follow.count(current->get_sym())) {
        if (!test_and_skip(statement_first, statement_follow, "expected a statement")) return;
        token* before = current;
        int scope = ids->scope_level(); size_t depth = return_types.size(); int loops = loop_depth;
        try { parse_statement(); }
        catch (const abandon_construct&) {
            restore_context(scope, depth, loops);
            if (current == before) advance();
            auto follow = statement_follow; follow.insert(S::semicolon_sym);
            test_and_skip(statement_first, follow, "expected statement", false);
            if (have(S::semicolon_sym)) advance();
            // Resuming exactly at the unexpected token: that statement is a guess.
            if (current == last_syntax_token) resumed_at_error = current;
        }
    }
}

void parser::parse_statement() {
	if (have(symbol::if_sym)) parse_if_statement();
	else if (have(symbol::loop_sym)) {
		// PAL:  start: body ; JMP start   (only an EXIT leaves the loop)
		const int start = gen->next_address();
		loop_guard exits(loop_exits);
		parse_loop_statement();
		gen->emit("JMP", 0, start, "Back to the start of the loop.");
		patch_loop_exits();
	}
	else if (have(symbol::for_sym)) parse_for_statement();
	else if (have(symbol::while_sym)) parse_while_statement();
	else {
		parse_checked_simple_statement();
		return;
	}
	expect(S::semicolon_sym);
}

void parser::parse_simple_statement() {
	if (have(symbol::identifier)) {
		// Either an assignment  id := expression   or a procedure call  id [ ( actuals ) ].
		token* lhs = current;
		lille_type lhs_type;
		lille_kind lhs_kind;
		bool declared = ids->lookup(lhs->get_identifier_value(), lhs_type, lhs_kind);
		if (!declared) semantic_error(lhs, 81);                       // identifier not declared
		advance();
		// "=" written for ":=": report it and still parse the assignment.
		if (have(symbol::equals_sym)) syntax_error("expected " + symbol(S::becomes_sym).symtostr());
		if (have(symbol::becomes_sym) || have(symbol::equals_sym)) {
			// Only variables and reference parameters may be assigned (#85).
			if (declared && !modifiable(lhs_kind)) semantic_error(lhs, 85);
			advance(); parse_expression();
			if (declared && !compatible(lhs_type.get_type(), last_expr_type)) semantic_error(lhs, 93);  // LHS/RHS types
			// PAL: the expression's value is on the stack; store it in the target.
			if (declared) gen_store(lhs->get_identifier_value(), lhs_type, lhs_kind, last_expr_type);
		}
		else if (have(symbol::left_paren_sym)) {
			// PAL: MST, push the actuals, CAL.
			const string callee = lhs->get_identifier_value();
			if (declared) gen_mark(callee);
			actual_params actuals = parse_actual_parameters(declared ? callee : "");
			if (declared) {
				if (lhs_type.get_type() != lille_type::type_proc) semantic_error(lhs, 90);   // must name a procedure
				else check_call(lhs, actuals);
				gen_call(callee, static_cast<int>(actuals.types.size()));
			}
		}
		else if (declared) {
			// Procedure call without an argument list: the procedure must take no parameters.
			if (lhs_type.get_type() != lille_type::type_proc) semantic_error(lhs, 90);
			else check_call(lhs, actual_params{});
			gen_mark(lhs->get_identifier_value());
			gen_call(lhs->get_identifier_value(), 0);
		}
		return;
	}
	if (have(symbol::exit_sym)) {
		token* exit_token = current; advance();
		if (loop_depth == 0) semantic_error(exit_token, 89);          // EXIT only inside a loop
		if (have(symbol::when_sym)) {
			advance(); token* start = current; parse_expression(); require_boolean(start);
			// PAL: JIF jumps when the condition is FALSE (stay in the loop).
			// JIF does not pop the condition, so it is dropped on both paths.
			const int stay = gen->emit("JIF", 0, 0, "EXIT WHEN: condition false, stay in the loop.");
			gen->emit_opr(code_gen::op_drop, "Drop the condition.");
			const int leave = gen->emit("JMP", 0, 0, "EXIT: leave the loop.");
			if (!loop_exits.empty()) loop_exits.back().push_back(leave);
			gen->patch(stay, gen->next_address());
			gen->emit_opr(code_gen::op_drop, "Drop the condition.");
		} else {
			const int leave = gen->emit("JMP", 0, 0, "EXIT: leave the loop.");
			if (!loop_exits.empty()) loop_exits.back().push_back(leave);
		}
	} else if (have(symbol::return_sym)) {
		token* ret = current;
		advance();
		if (is_expression_start()) {
			parse_expression();
			// PAL: OPR 1 returns the value on top of the stack to the caller.
			if (!return_types.empty() && return_types.back() != lille_type::type_unknown) {
				gen_convert(last_expr_type, return_types.back());
				gen->emit_opr(code_gen::op_func_return, "RETURN: function result.");
			}
			if (!function_has_return.empty()) function_has_return.back() = true;
			if (return_types.empty() || return_types.back() == lille_type::type_unknown) semantic_error(ret, 88);   // procedures/main cannot return a value
			else if (return_types.back() != lille_type::type_func &&
			         !compatible(return_types.back(), last_expr_type)) semantic_error(ret, 87);   // value must match the function's result type
		} else if (!return_types.empty() && return_types.back() != lille_type::type_unknown) {
			// "return;" with no value is allowed in the main program and in a
			// procedure (lille static semantics (e)), but a function must return
			// a value. Count it as the function's return so error 109 is not
			// reported as well for the same mistake.
			function_has_return.back() = true;
			if (return_types.back() != lille_type::type_func) semantic_error(ret, 87);
		} else if (return_types.empty()) {
			gen->emit("JMP", 0, 0, "RETURN in the main program: halt.");
		} else {
			gen->emit_opr(code_gen::op_proc_return, "RETURN from procedure.");
		}
	} else if (have(symbol::read_sym)) {
		// Every item read must be a declared, assignable variable.
		advance(); bool paren = have(symbol::left_paren_sym); if (paren) advance();
		for (;;) {
			token* target = current;
			expect(symbol::identifier);
			lille_type t; lille_kind k;
			if (!ids->lookup(target->get_identifier_value(), t, k)) semantic_error(target, 81);
			else if (!modifiable(k)) semantic_error(target, 85);
			else if (!is_numeric(t.get_type()) && t.get_type() != lille_type::type_unknown) semantic_error(target, 86);
			else if (target->get_sym() == S::identifier) gen_read(target->get_identifier_value(), t, k);   // PAL: RDI / RDR
			if (!have(symbol::comma_sym)) break;
			advance();
		}
		if (paren) expect(symbol::right_paren_sym);
	} else if (have(symbol::write_sym) || have(symbol::writeln_sym)) {
		bool writeln = have(symbol::writeln_sym); advance();
		bool paren = have(symbol::left_paren_sym); if (paren) advance();
		if (!writeln || (paren && !have(symbol::right_paren_sym)) || (!paren && is_expression_start())) {
			for (;;) {
				token* item = current;
				parse_expression();
				if (last_expr_type != lille_type::type_unknown &&
				    last_expr_type != lille_type::type_string && !is_numeric(last_expr_type))
					semantic_error(item, 84);
				gen->emit_opr(code_gen::op_write, "Write the value.");   // PAL: OPR 20 writes and pops
				if (!have(symbol::comma_sym)) break;
				advance();
			}
		}
		if (paren) expect(symbol::right_paren_sym);
		if (writeln) gen->emit_opr(code_gen::op_newline, "WRITELN: end the line.");
	} else if (have(symbol::null_sym)) advance();
	else { syntax_error("expected a simple statement"); throw abandon_construct{}; }
}

bool parser::is_expression_start() const {
	return have(symbol::identifier) || have(symbol::integer) || have(symbol::real_num) || have(symbol::strng) ||
		have(symbol::true_sym) || have(symbol::false_sym) || have(symbol::not_sym) || have(symbol::odd_sym) ||
		have(symbol::left_paren_sym) || have(symbol::plus_sym) || have(symbol::minus_sym) || have(symbol::eof_sym);
}

// Parses ( expr {, expr} ) and returns the type and assignability of each actual.
// The result is local to this call so nested calls cannot overwrite it.
// PAL: 'callee' (empty if unknown) tells how each actual is passed:
//   VALUE formal -> push the value (converted to real if the formal is real),
//   REF formal   -> push the variable's address.
parser::actual_params parser::parse_actual_parameters(const string& callee) {
	actual_params actuals;
	vector<lille_type::lille_ty> callee_types;
	vector<lille_kind::lille_knd> callee_modes;
	if (!callee.empty()) ids->signature(callee, callee_types, callee_modes);
	const bool predefined = !callee.empty() && ids->is_predefined(callee);

	auto parse_one = [&]() {
		const size_t i = actuals.types.size();
		const bool by_reference = i < callee_modes.size() && callee_modes[i] == lille_kind::ref_param;
		want_address = by_reference;
		parse_expression();
		want_address = false;
		actuals.types.push_back(last_expr_type); actuals.lvalues.push_back(last_expr_lvalue);
		if (by_reference) return;
		if (predefined) {
			// The predefined functions accept any ARITH value, but their PAL code
			// converts exactly one type: int2real / int2string need an integer,
			// real2int / real2string need a real.
			const bool needs_integer = callee == "INT2REAL" || callee == "INT2STRING";
			if (needs_integer && last_expr_type == lille_type::type_real)
				gen->emit_opr(code_gen::op_real2int, "Argument must be an integer.");
			else if (!needs_integer && last_expr_type == lille_type::type_integer)
				gen->emit_opr(code_gen::op_int2real, "Argument must be a real.");
		} else if (i < callee_types.size()) {
			gen_convert(last_expr_type, callee_types[i]);
		}
	};

	expect(symbol::left_paren_sym);
	if (!have(symbol::right_paren_sym)) {
		parse_one();
		while (have(symbol::comma_sym)) { advance(); parse_one(); }
	}
	expect(symbol::right_paren_sym);
	return actuals;
}

// PAL for  IF c1 THEN s1 ELSIF c2 THEN s2 ELSE s3 END IF:
//        c1 ; JIF L1 ; drop ; s1 ; JMP end
//   L1:  drop ; c2 ; JIF L2 ; drop ; s2 ; JMP end
//   L2:  drop ; s3
//   end:
// JIF jumps when the condition is FALSE and leaves it on the stack, so it is
// dropped on both paths. The JIF and JMP targets are back-patched.
void parser::parse_if_statement() {
	vector<int> to_end;   // the JMP at the end of each THEN part
	auto parse_branch = [this, &to_end]() {
		const unsigned before = syntax_count;
		token* condition = current;
		parse_expression();
		expect(S::then_sym);
		// Only check the condition's type after recognizing a complete header.
		if (syntax_count == before) require_boolean(condition);
		const int if_false = gen->emit("JIF", 0, 0, "IF: condition false, go to the next part.");
		gen->emit_opr(code_gen::op_drop, "Drop the condition.");
		parse_statement_list();
		to_end.push_back(gen->emit("JMP", 0, 0, "Skip the rest of the IF."));
		gen->patch(if_false, gen->next_address());
		gen->emit_opr(code_gen::op_drop, "Drop the condition.");
	};

	expect(S::if_sym);
	parse_branch();
	while (have(S::elsif_sym)) {
		advance();
		parse_branch();
	}
	if (have(S::else_sym)) {
		advance();
		parse_statement_list();
	}
	for (int jump : to_end) gen->patch(jump, gen->next_address());
	expect(S::end_sym);
	expect(S::if_sym);
}

void parser::parse_loop_statement() {
    if (have(S::loop_sym)) {
        advance();
    } else {
        syntax_error("expected " + symbol(S::loop_sym).symtostr());
        auto sync = statement_first;
        sync.insert(statement_follow.begin(), statement_follow.end());

        // A statement start can stand in for a missing opening LOOP. Keep it
        // for the body parser, and let this loop consume its own END LOOP.
        if (test_and_skip({S::loop_sym}, sync, "expected opening LOOP", false))
            advance();
        else if (!statement_first.count(current->get_sym()))
            throw abandon_construct{};
    }

    ++loop_depth;
    parse_statement_list();
    --loop_depth;
    expect(S::end_sym);
    expect(S::loop_sym);
}

// for id IN [REVERSE] range loop-statement
// The range is evaluated in the ENCLOSING scope; the loop variable (an INTEGER
// of kind FOR_IDENT, not assignable) lives in its own scope that exists only
// while the loop body is parsed.
//
// PAL: the loop counter and the final value get two cells in the current
// frame (FOR loops do not open a new frame). For  FOR i IN a .. b:
//         a ; STO i ; b ; STO limit
//   test: LDV i ; LDV limit ; OPR <= ; JIF done ; drop
//         body
//         LDV i ; LCI 1 ; OPR + ; STO i ; JMP test
//   done: drop
// REVERSE starts at b, counts down and tests >= a. EXITs jump past "done".
void parser::parse_for_statement() {
	expect(symbol::for_sym); token* loop_name = current; expect(symbol::identifier);
	expect(symbol::in_sym);
	const bool reverse = have(symbol::reverse_sym);
	if (reverse) advance();
	const int counter = allocate();
	const int limit = allocate();
	parse_range(
		[&]() { gen->emit("STO", 0, reverse ? limit : counter, reverse ? "FOR: store the final value." : "FOR: store the start value in the counter."); },
		[&]() { gen->emit("STO", 0, reverse ? counter : limit, reverse ? "FOR: store the start value in the counter." : "FOR: store the final value."); });
	ids->enter_scope();
	if (!ids->insert(loop_name->get_identifier_value(), lille_type(lille_type::type_integer), lille_kind(lille_kind::for_ident), loop_name->get_line_number(), loop_name->get_pos_on_line())) semantic_error(loop_name, 82);
	ids->set_location(loop_name->get_identifier_value(), frame_level(), counter);

	const int test = gen->emit("LDV", 0, counter, "FOR: load the counter.");
	gen->emit("LDV", 0, limit, "FOR: load the final value.");
	gen->emit_opr(reverse ? code_gen::op_ge : code_gen::op_le, reverse ? "FOR: counter >= final value?" : "FOR: counter <= final value?");
	const int done = gen->emit("JIF", 0, 0, "FOR: finished, leave the loop.");
	gen->emit_opr(code_gen::op_drop, "Drop the test.");
	{
		loop_guard exits(loop_exits);
		parse_loop_statement();
		gen->emit("LDV", 0, counter, "FOR: load the counter.");
		gen->emit("LCI", 0, 1, "FOR: step of 1.");
		gen->emit_opr(reverse ? code_gen::op_sub : code_gen::op_add, reverse ? "FOR: count down." : "FOR: count up.");
		gen->emit("STO", 0, counter, "FOR: store the counter.");
		gen->emit("JMP", 0, test, "FOR: test again.");
		gen->patch(done, gen->next_address());
		gen->emit_opr(code_gen::op_drop, "Drop the test.");
		patch_loop_exits();
	}
	ids->exit_scope();
}

// PAL:  test: condition ; JIF done ; drop ; body ; JMP test
//       done: drop                     (EXITs jump past this drop)
void parser::parse_while_statement() {
	expect(symbol::while_sym);
	const int test = gen->next_address();
	token* start = current; parse_expression(); require_boolean(start);
	const int done = gen->emit("JIF", 0, 0, "WHILE: condition false, leave the loop.");
	gen->emit_opr(code_gen::op_drop, "Drop the condition.");
	loop_guard exits(loop_exits);
	parse_loop_statement();
	gen->emit("JMP", 0, test, "WHILE: test the condition again.");
	gen->patch(done, gen->next_address());
	gen->emit_opr(code_gen::op_drop, "Drop the condition.");
	patch_loop_exits();
}

// range ::= simple-expression .. simple-expression   (both bounds INTEGER, #104)
// PAL: the caller says what to do with each bound once its value is on the stack.
void parser::parse_range(const std::function<void()>& after_lower, const std::function<void()>& after_upper) {
	token* start = current;
	parse_simple_expression();
	if (last_expr_type != lille_type::type_integer && last_expr_type != lille_type::type_unknown) semantic_error(start, 104);
	if (after_lower) after_lower();
	expect(symbol::range_sym);
	start = current;
	parse_simple_expression();
	if (last_expr_type != lille_type::type_integer && last_expr_type != lille_type::type_unknown) semantic_error(start, 104);
	if (after_upper) after_upper();
}

/* ======================================================================
 *  Expressions  (each routine leaves its result type in last_expr_type)
 * ====================================================================== */

bool parser::is_relop() const {
	return have(symbol::greater_than_sym) || have(symbol::less_than_sym) || have(symbol::equals_sym) ||
		have(symbol::not_equals_sym) || have(symbol::less_or_equal_sym) || have(symbol::greater_or_equal_sym);
}
bool parser::is_addop() const { return have(symbol::plus_sym) || have(symbol::minus_sym); }
bool parser::is_multop() const { return have(symbol::asterisk_sym) || have(symbol::slash_sym); }

// expression ::= simple-expression [ relop simple-expression | IN range ]   -> BOOLEAN when a relation is present
// PAL: both operands are on the stack; one OPR compares them (10 to 15).
//      x IN a .. b  becomes  x >= a AND x <= b, with x duplicated first.
void parser::parse_expression() {
    unsigned before = syntax_count;
	parse_simple_expression();
	if (is_relop()) {
		auto lhs = last_expr_type; token* op = current; const auto relop = current->get_sym(); advance(); parse_simple_expression();
		// Operands must have matching types (an integer may be compared with a real).
		if (!compatible(lhs, last_expr_type) && !compatible(last_expr_type, lhs)) semantic_error(op, 114);
		// The lille type rules give relational operators only ARITH or BOOLEAN
		// operands ("<simple_expr> : ARITH <relop> <simple_expr> : ARITH" and the
		// same for BOOLEAN), so comparing two strings is an error (#128). The PAL
		// machine could not run it either: its comparisons reject strings.
		else if (lhs == lille_type::type_string && last_expr_type == lille_type::type_string) semantic_error(op, 128);
		gen_numeric_operands(lhs, last_expr_type);
		switch (relop) {
		case symbol::equals_sym: gen->emit_opr(code_gen::op_eq, "Compare: =."); break;
		case symbol::not_equals_sym: gen->emit_opr(code_gen::op_ne, "Compare: <>."); break;
		case symbol::less_than_sym: gen->emit_opr(code_gen::op_lt, "Compare: <."); break;
		case symbol::greater_or_equal_sym: gen->emit_opr(code_gen::op_ge, "Compare: >=."); break;
		case symbol::greater_than_sym: gen->emit_opr(code_gen::op_gt, "Compare: >."); break;
		default: gen->emit_opr(code_gen::op_le, "Compare: <=."); break;
		}
		last_expr_type = lille_type::type_boolean; last_expr_lvalue = false;
	}
	else if (have(symbol::in_sym)) {
		token* op = current;
		if (last_expr_type != lille_type::type_integer && last_expr_type != lille_type::type_unknown) semantic_error(op, 102);
		advance();
		gen->emit_opr(code_gen::op_dup, "IN: keep a copy of the value.");
		parse_range(
			[this]() {
				gen->emit_opr(code_gen::op_ge, "IN: value >= lower bound?");
				gen->emit_opr(code_gen::op_swap, "IN: bring the value copy to the top.");
			},
			[this]() {
				gen->emit_opr(code_gen::op_le, "IN: value <= upper bound?");
				gen->emit_opr(code_gen::op_and, "IN: both must hold.");
			});
		last_expr_type = lille_type::type_boolean; last_expr_lvalue = false;
	}
    if (syntax_count != before) { last_expr_type = lille_type::type_unknown; last_expr_lvalue = false; }
}

// simple-expression ::= expr2 { & expr2 }   (string concatenation, both sides STRING)
void parser::parse_simple_expression() {
	parse_expr2();
	while (have(symbol::ampersand_sym)) {
		token* op = current; auto lhs = last_expr_type; advance(); parse_expr2();
		bool known = lhs != lille_type::type_unknown && last_expr_type != lille_type::type_unknown;
		if (known && (lhs != lille_type::type_string || last_expr_type != lille_type::type_string)) semantic_error(op, 115);
		gen->emit_opr(code_gen::op_concat, "Concatenate strings.");   // PAL: OPR 8
		last_expr_type = known ? lille_type::type_string : lille_type::type_unknown; last_expr_lvalue = false;
	}
}

// expr2 ::= term { (+ | - | OR) term }
// PAL: postfix order. The left operand's code is already emitted, the right
// operand's code follows, then the operator's OPR (3, 4 or 30).
void parser::parse_expr2() {
	parse_term();
	while (is_addop() || have(symbol::or_sym)) {
		token* op = current; auto lhs = last_expr_type; auto oper = current->get_sym(); advance(); parse_term();
		if (oper == symbol::or_sym) {
			bool known = lhs != lille_type::type_unknown && last_expr_type != lille_type::type_unknown;
			if (known && (lhs != lille_type::type_boolean || last_expr_type != lille_type::type_boolean)) semantic_error(op, 103);
			gen->emit_opr(code_gen::op_or, "Logical OR.");
			last_expr_type = known ? lille_type::type_boolean : lille_type::type_unknown;
		}
		else {
			gen_numeric_operands(lhs, last_expr_type);
			gen->emit_opr(oper == symbol::plus_sym ? code_gen::op_add : code_gen::op_sub, oper == symbol::plus_sym ? "Add." : "Subtract.");
			last_expr_type = arithmetic_result(op, lhs, last_expr_type);
		}
		last_expr_lvalue = false;
	}
}

// term ::= factor { (* | / | AND) factor }
// PAL: OPR 5, 6 or 29 after both operands.
void parser::parse_term() {
	parse_factor();
	while (is_multop() || have(symbol::and_sym)) {
		token* op = current; auto lhs = last_expr_type; auto oper = current->get_sym(); advance(); parse_factor();
		if (oper == symbol::and_sym) {
			bool known = lhs != lille_type::type_unknown && last_expr_type != lille_type::type_unknown;
			if (known && (lhs != lille_type::type_boolean || last_expr_type != lille_type::type_boolean)) semantic_error(op, 103);
			gen->emit_opr(code_gen::op_and, "Logical AND.");
			last_expr_type = known ? lille_type::type_boolean : lille_type::type_unknown;
		}
		else {
			gen_numeric_operands(lhs, last_expr_type);
			gen->emit_opr(oper == symbol::asterisk_sym ? code_gen::op_mul : code_gen::op_div, oper == symbol::asterisk_sym ? "Multiply." : "Divide.");
			last_expr_type = arithmetic_result(op, lhs, last_expr_type);
		}
		last_expr_lvalue = false;
	}
}

// factor ::= (+|-) primary | primary [ ** primary ]
// PAL: unary minus is OPR 2 (negate); ** is OPR 7, whose exponent must be an
// integer and whose result has the type of the base, just like Lille.
void parser::parse_factor() {
	// The factor alternatives are LL(1): unary addop starts only the signed
	// primary alternative; all other factor starts are in FIRST(primary).
	if (is_addop()) {
		token* op = current; const bool negate = have(symbol::minus_sym); advance(); parse_primary();
		if (!is_numeric(last_expr_type) && last_expr_type != lille_type::type_unknown) { semantic_error(op, 116); last_expr_type = lille_type::type_unknown; }
		if (negate) gen->emit_opr(code_gen::op_negate, "Negate.");
		last_expr_lvalue = false;
		return;
	}
	parse_primary();
	if (have(symbol::power_sym)) {
		token* op = current; auto lhs = last_expr_type; advance();
		token* exponent = current;
		parse_primary();
		// Unlike other arithmetic operators, ** requires an integer exponent.
		if (lhs == lille_type::type_unknown || last_expr_type == lille_type::type_unknown)
			last_expr_type = lille_type::type_unknown;
		else if (!is_numeric(lhs)) { semantic_error(op, 116); last_expr_type = lille_type::type_unknown; }
		else if (last_expr_type != lille_type::type_integer) { semantic_error(op, 119); last_expr_type = lille_type::type_unknown; }
		else last_expr_type = lhs;
		// PAL: OPR 7 treats a negative exponent like 1 (it returns the base),
		// so x ** e is generated as  if e < 0 then 1 / (x ** -e) else x ** e.
		// A literal exponent can never be negative, so it needs no test.
		if (exponent->get_sym() == symbol::integer) gen->emit_opr(code_gen::op_power, "Exponentiation.");
		else gen_power(lhs);
		last_expr_lvalue = false;
	}
}

void parser::parse_primary() {
	// PAL: an actual for a REF formal needs an address. The request is taken
	// here, by the first primary of that actual, so inner primaries never see it.
	const bool address_wanted = want_address;
	want_address = false;
    if (!test_and_skip(primary_first, primary_follow, "expected an expression primary")) {
        last_expr_type = lille_type::type_unknown;
        last_expr_lvalue = false;
        return;
    }

	if (have(symbol::not_sym) || have(symbol::odd_sym)) {
		// NOT needs a BOOLEAN operand, ODD needs an INTEGER operand; both yield BOOLEAN.
		token* unary = current; auto op = current->get_sym(); advance(); parse_expression();
		if (op == symbol::not_sym && last_expr_type != lille_type::type_boolean && last_expr_type != lille_type::type_unknown) semantic_error(unary, 103);
		else if (op == symbol::odd_sym && last_expr_type != lille_type::type_integer && last_expr_type != lille_type::type_unknown) semantic_error(unary, 102);
		if (op == symbol::not_sym) gen->emit_opr(code_gen::op_not, "Logical NOT.");
		else gen_odd();
		last_expr_type = lille_type::type_boolean; last_expr_lvalue = false;
	}
	else if (have(symbol::left_paren_sym)) {
		advance(); parse_expression(); expect(symbol::right_paren_sym);
		last_expr_lvalue = false;
	}
	else if (have(symbol::identifier)) {
		token* name = current; lille_type typ; lille_kind kind;
		const string id = name->get_identifier_value();
		bool declared = ids->lookup(id, typ, kind);
		if (!declared) semantic_error(name, 81);                      // identifier not declared
		advance();
		last_expr_type = lille_type::type_unknown; last_expr_lvalue = false;
		if (have(symbol::left_paren_sym)) {
			// identifier ( actuals )  : must be a function call.
			// PAL: MST, actuals, CAL; OPR 1 in the function leaves the result on the stack.
			if (declared) gen_mark(id);
			actual_params actuals = parse_actual_parameters(declared ? id : "");
			if (declared) {
				if (typ.get_type() != lille_type::type_func) semantic_error(name, 121);
				else { check_call(name, actuals); last_expr_type = ids->function_return_type(id); }
				gen_call(id, static_cast<int>(actuals.types.size()));
			}
		}
		else if (declared) {
			if (typ.get_type() == lille_type::type_func) {
				// A function without an argument list is a call with no arguments: only legal if it has no parameters.
				vector<lille_type::lille_ty> expected; vector<lille_kind::lille_knd> modes;
				ids->signature(id, expected, modes);
				if (!expected.empty()) semantic_error(name, 121);
				else last_expr_type = ids->function_return_type(id);
				gen_mark(id);
				gen_call(id, 0);
			}
			else if (typ.get_type() == lille_type::type_proc || typ.get_type() == lille_type::type_prog) semantic_error(name, 91);   // not a value
			else {
				last_expr_type = typ.get_type();
				last_expr_lvalue = modifiable(kind);
				// PAL: push the address (REF actual) or the value.
				if (address_wanted && !kind.is_kind(lille_kind::constant)) gen_address(id, kind);
				else gen_load(id, typ, kind);
			}
		}
	}
	else if (have(symbol::integer) || have(symbol::real_num) || have(symbol::strng) || have(symbol::true_sym) || have(symbol::false_sym)) {
		last_expr_type = token_type(current); last_expr_lvalue = false;
		gen_literal(current);   // PAL: LCI, LCR, LCS, or OPR 17 / 18 for TRUE / FALSE
		advance();
	}
	// eof is a reserved word of type BOOLEAN (lille type rule "eof -> BOOLEAN").
	else if (have(symbol::eof_sym)) {
		last_expr_type = lille_type::type_boolean; last_expr_lvalue = false;
		gen->emit_opr(code_gen::op_eof, "EOF: is the input finished?");   // PAL: OPR 19
		advance();
	}
	else { syntax_error("expected an expression primary"); throw abandon_construct{}; }
}
