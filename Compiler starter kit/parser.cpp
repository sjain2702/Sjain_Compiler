/*
 * parser.cpp - LL(1) recursive-descent parser following the course Lille
 * syntax handout.  The expression functions mirror its precedence levels.
 *
 * Student : Shlok Jain
 * Course  : CSC-4510
 *
 * Final phase: enforce integer exponent types (Lecture 10).
 * AI-assisted change; review and attribution per course syllabus.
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

parser::parser(scanner* s, error_handler* e, id_table* table) : scan(s), errors(e), current(nullptr), ids(table) {
	advance();
}

/* ======================================================================
 *  Semantic helper routines
 * ====================================================================== */

// Report a semantic error at the given token (line/position come from the token).
void parser::semantic_error(token* tok, int code) { errors->flag(tok, code); }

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
	vector<lille_type::lille_ty> expected; vector<lille_kind::lille_knd> modes;
	ids->signature(name->get_identifier_value(), expected, modes);
	if (expected.size() != actuals.types.size()) { semantic_error(name, 97); return; }
	for (size_t i = 0; i < expected.size(); ++i) {
		if (!compatible(expected[i], actuals.types[i])) semantic_error(name, 98);
		if (modes[i] == lille_kind::ref_param) {
			// A reference parameter must receive exactly the same type and an assignable variable.
			if (expected[i] != actuals.types[i] && actuals.types[i] != lille_type::type_unknown) semantic_error(name, 98);
			if (!actuals.lvalues[i]) semantic_error(name, 99);
		}
	}
}

/* ======================================================================
 *  Scanner interface helpers
 * ====================================================================== */

bool parser::have(symbol::symbol_type s) const { return scan->have(s); }

void parser::advance() { current = scan->get_token(); }
