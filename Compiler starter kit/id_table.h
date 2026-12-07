/*
 * idtable.h
 *
 * Written:            1 June 2020
 * Last modified:      1 June 2023
 *      Author: Michael Oudshoorn
 *
 * ---------------------------------------------------------------------
 * Modified for the Semantic Analysis phase
 * Student : Shlok Jain
 * Course  : CSC-4510
 * Completed Compiler: trace flag per entry and a debug(on/off) flag for pragmas;
 * the predefined functions follow the lille handout (real2int, int2real,
 * int2string, real2string, each taking an ARITH argument).
 *
 * Error Recovery phase: allow abnormal scope cleanup without a normal-exit dump.
 * Code Generation phase: every entry also records where it lives at run time
 * (frame level and displacement for data, frame level and code address for
 * routines) and, for a constant, its value written as a PAL operand.
 * is_traced() tells the code generator whether to emit trace code for a
 * variable (pragma trace(v), or debug(on) for every variable).
 * Description of modifications:
 *   The identifier table is implemented as an ARRAY OF BINARY SEARCH
 *   TREES.  roots[k] is the root of the BST holding every identifier
 *   declared at scope level k; the array index IS the scope level, and
 *   current_scope is the index of the innermost active scope.
 *
 *   Operations:
 *     enter_scope()   - activate the next scope level with an empty BST.
 *     exit_scope()    - print the whole table (all active levels, including
 *                       the one being left), THEN free that level's BST and
 *                       deactivate the level.
 *     insert()        - BST insert into the CURRENT scope only (fails if the
 *                       name is already declared in this scope).
 *     lookup()        - search the current scope's BST, then each enclosing
 *                       scope outward (innermost declaration wins).
 *   Every entry stores name, type, kind, scope level, line, position, the
 *   constant/initial value, and for routines the parameter types/modes and
 *   the return type.
 * ---------------------------------------------------------------------
 */

#ifndef ID_TABLE_H_
#define ID_TABLE_H_

#include <iostream>
#include <string>
#include <vector>

#include "token.h"
#include "error_handler.h"
#include "lille_type.h"
#include "lille_kind.h"

using namespace std;

class id_table {
private:
	// One node of a scope's binary search tree (ordered by identifier name).
	struct entry {
		string name; lille_type type; lille_kind kind; int scope, line, position;
		string value;                     // constant / initial value, if any
		entry* left = nullptr; entry* right = nullptr;
		vector<lille_type::lille_ty> parameter_types;   // routines: formal types in order
		vector<lille_kind::lille_knd> parameter_modes;  // routines: VALUE_PARAM / REF_PARAM
		lille_type::lille_ty return_type = lille_type::type_unknown; // functions only
		bool predefined = false;          // true for built-in library routines
		bool traced = false;              // set by pragma trace(v), cleared by untrace(v)
		// Code generation. For a variable, parameter or FOR variable: 'level' is the
		// frame (routine nesting level, main program = 1) that holds it and 'offset'
		// its displacement in that frame. For a procedure or function: 'level' is the
		// frame level of its body and 'offset' the code address of its first instruction.
		int level = 0;
		int offset = 0;
		string pal_value;                 // constants: value as a PAL operand (e.g. -5, 2.5, TRUE)
		entry(const string& n, lille_type t, lille_kind k, int s, int l, int p, const string& v)
			: name(n), type(t), kind(k), scope(s), line(l), position(p), value(v) {}
	};

	static constexpr int MAX_SCOPES = 128;
	entry* roots[MAX_SCOPES]{};      // roots[level] = BST of identifiers declared at that level
	int current_scope = -1;          // innermost active scope level (-1 = none yet)
	bool trace_all = false;          // pragma debug(on): trace every variable
	error_handler* error;

	entry* find_in_scope(entry* root, const string& name) const;   // BST search in ONE scope
	entry* find_visible(const string& name) const;                 // search current scope outward
	void free_tree(entry* root);                                   // post-order delete of a BST
	void print_tree(entry* root) const;                            // INORDER traversal + print
	void print_entry(const entry* e) const;                        // one table row
	void print_active_scopes(const string& banner);                // whole table, levels 0..current

public:
	id_table(error_handler* err);
	~id_table();

	void dump_id_table(bool dump_all = true);   // dump_all: every active level; false: current level only
	void enter_scope();
	void exit_scope(bool normal_exit = true);   // prints on normal exit, then removes the scope
	int scope_level() const;
	bool insert(const string& name, lille_type type, lille_kind kind, int line, int position, const string& value = "");
	void remove_from_current_scope(const string& name);
	bool contains(const string& name) const;
	bool lookup(const string& name, lille_type& type, lille_kind& kind) const;
	void set_signature(const string& name, const vector<lille_type::lille_ty>& types, const vector<lille_kind::lille_knd>& modes);
	bool signature(const string& name, vector<lille_type::lille_ty>& types, vector<lille_kind::lille_knd>& modes) const;
	void set_value(const string& name, const string& value);
	void set_return_type(const string& name, lille_type::lille_ty type);
	lille_type::lille_ty function_return_type(const string& name) const;
	void declare_builtins();                    // pre-declare the Lille library functions in the current scope
	// Pragmas trace(v) / untrace(v): returns 0 on success, 81 if v is not declared
	// and in scope, 72 if v is not a variable or parameter.
	int set_trace(const string& name, bool on);
	void set_trace_all(bool on);                // pragma debug(on) / debug(off)
	bool tracing_all() const;

	// Code generation support.
	void set_location(const string& name, int level, int offset);         // entry in the CURRENT scope
	bool location(const string& name, int& level, int& offset) const;     // visible entry
	void set_pal_value(const string& name, const string& value);          // entry in the CURRENT scope
	string pal_value(const string& name) const;
	bool is_predefined(const string& name) const;
	bool is_traced(const string& name) const;                             // trace(v) or debug(on) applies to name
};

#endif /* ID_TABLE_H_ */
