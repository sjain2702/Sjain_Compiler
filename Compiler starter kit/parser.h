/*
 * parser.h - recursive-descent parser for the Lille grammar, extended with
 *            static semantic analysis driven by the symbol table.
 *
 * Student : Shlok Jain
 * Course  : CSC-4510
 *
 * Error Recovery phase: grammar-based FIRST/FOLLOW synchronization,
 * EOF-safe token advancement, and construct context restoration.
 * AI-assisted implementation; review and attribution per course syllabus.
 * Code Generation phase (bonus): the parser also drives the PAL code
 * generator. Each construct emits its PAL instructions as soon as it has been
 * parsed and type checked (syntax-directed translation). frames tracks the
 * run-time frame of each routine being compiled and loop_exits the pending
 * EXIT jumps of each enclosing loop.
 * Completed Compiler: modifiable() decides whether a variable or parameter
 * may be assigned, read into, or passed to a REF formal.
 * Description of modifications (Semantic Analysis phase):
 *   Semantic checking is performed during parsing ("syntax-directed").  Each
 *   expression parse function leaves the type of the expression it parsed in
 *   last_expr_type (and whether it was an assignable variable in
 *   last_expr_lvalue).  Declarations are inserted into the id_table, and
 *   every identifier use is resolved with id_table::lookup.
 */
#ifndef PARSER_H_
#define PARSER_H_

#include "scanner.h"
#include "id_table.h"
#include "code_gen.h"
#include <functional>
#include <vector>
#include <initializer_list>
#include <set>

class parser {
private:
	// One formal parameter waiting to be inserted into the routine's own scope.
	struct pending_param {
		std::string name;
		lille_type::lille_ty type;
		lille_kind::lille_knd mode;
		token* tok;                   // used for the line/position and for error reports
	};
	// Types / assignability of the actual parameters of ONE call.  Kept local
	// to each call so that nested calls such as f(g(x)) cannot clobber each other.
	struct actual_params {
		std::vector<lille_type::lille_ty> types;
		std::vector<bool> lvalues;
	};

	 scanner* scan;
	 error_handler* errors;
	 token* current;
	 id_table* ids;
	 code_gen* gen;

	 // ---- Code generation state ----
	 // One frame per routine being compiled (main program = frame level 1).
	 // next_offset is the next free displacement in it: parameters first, then
	 // variables, then FOR-loop slots and a scratch cell for READ into a REF
	 // parameter. Its final value sizes the routine's INC instruction.
	 struct frame { int next_offset = 0; int scratch = -1; };
	 std::vector<frame> frames;
	 // Addresses of the EXIT jumps of each enclosing loop, patched to the
	 // first instruction after the loop once the loop is finished.
	 std::vector<std::vector<int>> loop_exits;
	 // Set while parsing an actual for a REF formal: the identifier's address,
	 // not its value, is pushed.
	 bool want_address = false;

	 int frame_level() const { return static_cast<int>(frames.size()); }
	 int allocate();                                                            // new cell in the current frame
	 void gen_load(const string& name, lille_type type, lille_kind kind);       // push an identifier's value
	 void gen_address(const string& name, lille_kind kind);                     // push an identifier's address
	 void gen_store(const string& name, lille_type type, lille_kind kind, lille_type::lille_ty value_type);
	 void gen_read(const string& name, lille_type type, lille_kind kind);
	 void gen_mark(const string& routine);                                       // MST before a call
	 void gen_call(const string& routine, int actuals);                         // CAL
	 void gen_convert(lille_type::lille_ty from, lille_type::lille_ty to);      // integer -> real when needed
	 void gen_numeric_operands(lille_type::lille_ty lhs, lille_type::lille_ty rhs); // make both operands the same type
	 void gen_literal(token* tok);
	 void gen_power(lille_type::lille_ty base);                                 // ** that allows a negative exponent
	 void gen_odd();                                                            // ODD that is right for negative numbers
	 void gen_trace(const string& name, lille_type type, lille_kind kind);      // pragma trace: print name = value
	 void patch_loop_exits();

	 // Declaration bookkeeping
	 std::vector<token*> declared_tokens;
	 lille_type::lille_ty declared_type = lille_type::type_unknown;
	 std::vector<pending_param> pending_parameters;
	 std::vector<lille_type::lille_ty> formal_types;
	 std::vector<lille_kind::lille_knd> formal_modes;
	 bool parsing_function_params = false;

	 // Expression bookkeeping
	 lille_type::lille_ty last_expr_type = lille_type::type_unknown;
	 bool last_expr_lvalue = false;

	 // Context for return / exit checks
	 std::vector<lille_type::lille_ty> return_types;   // innermost routine's result type (unknown = procedure)
	 std::vector<bool> function_has_return;
	 int loop_depth = 0;

	 // Semantic helpers
	 void semantic_error(token* tok, int code);
	 lille_type::lille_ty token_type(token* tok) const;
	 bool compatible(lille_type::lille_ty lhs, lille_type::lille_ty rhs) const;
	 bool is_numeric(lille_type::lille_ty t) const;
	 lille_type::lille_ty arithmetic_result(token* op, lille_type::lille_ty l, lille_type::lille_ty r);
	 void require_boolean(token* where);
	 void check_call(token* name, const actual_params& actuals);
	 bool modifiable(lille_kind kind) const;   // assignable / readable-into / REF-actual?

	 // Scanner interface helpers
	 bool have(symbol::symbol_type s) const;
	 void advance();
	 void expect(symbol::symbol_type s);
	 void syntax_error(const string& expected);
	 bool is_type_start() const;
	 bool is_statement_start() const;
	 bool is_expression_start() const;

	 // Scheme 2: FIRST permits retry; FOLLOW is left for the caller.
	 using token_set = std::set<symbol::symbol_type>;
	 struct abandon_construct {};
	 static const token_set statement_first, statement_follow, declaration_first, declaration_follow, primary_first, primary_follow;
	 bool test_and_skip(const token_set& first, const token_set& follow, const string& expected, bool report = true);
	 token* last_syntax_token = nullptr;
	 unsigned syntax_count = 0;
	 bool defer_semantics = false;
	 std::vector<std::pair<token*, int>> deferred_semantics;
	 void parse_checked_simple_statement();
	 void restore_context(int scope, size_t routine_depth, int loops);

	 // Grammar productions
	 void parse_block(token* block_name);
	 void parse_declaration();
	 void parse_identifier_list();
	 void parse_type();
	 void parse_parameter_list();
	 void parse_parameter();
	 void parse_statement_list();
	 void parse_statement();
	 void parse_simple_statement();
	 void parse_if_statement();
	 void parse_loop_statement();
	 void parse_for_statement();
	 void parse_while_statement();
	 void parse_range(const std::function<void()>& after_lower = {}, const std::function<void()>& after_upper = {});
	 void parse_expression();
	 void parse_simple_expression();
	 void parse_expr2();
	 void parse_term();
	 void parse_factor();
	 void parse_primary();
	 actual_params parse_actual_parameters(const string& callee = "");
	 bool is_relop() const;
	 bool is_addop() const;
	 bool is_multop() const;

public:
	 parser(scanner* s, error_handler* e, id_table* table, code_gen* code);
	 void parse_program();
};

#endif
