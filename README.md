# Lille Compiler – Completed Compiler Project (CSC-4510)

Student: **Shlok Jain**

Semester: **Fall 2026**

## Project overview

The completed Lille compiler integrates all four required compiler components:

* Scanner – token recognition, lexical error detection, and token attributes.
* Parser – recursive-descent parsing based on the Lille grammar.
* Semantic Analysis – syntax-directed static semantic checking and scope management.
* Error Recovery – Scheme 2 using grammar-based FIRST and FOLLOW sets.

## Build and run

```bash
cd "Compiler starter kit"
make clean
make
./compiler tests/semantic/ok_nested_scopes_and_shadowing.lille
make test
```

* `make` builds the compiler executable.
* `make test` runs the automated regression suite (`tests/run_tests.sh`).
* Debugging mode is disabled for the final submission. Required error messages and symbol-table output remain enabled.

## Symbol table = array of BSTs (`id_table.h/.cpp`)

* `roots[k]` is the BST of identifiers declared at scope level `k`; the array index *is* the scope level.
* `enter_scope()` activates the next level with an empty BST.
* `insert()` does a BST insert into the **current** level only (returns false on a duplicate in that level).
* `lookup()` searches the current level's BST, then each enclosing level outward – inner declarations hide outer ones.
* `exit_scope()` **prints every active level (0..current, including the one being exited) using an inorder traversal, then frees that level's BST** and deactivates the level.
* Interrupted scopes can be cleaned up without producing misleading normal scope-exit output.
* Each entry stores name, type, kind, scope level, line, position, value, parameter types/modes, and return type.
* Level 0 = predefined library functions (`REAL2INT`, `INT2REAL`, `INT2STRING`, `REAL2STRING`) + the program name; level 1 = program block; each procedure/function body and each FOR loop opens one more level.

## Semantic checks (done in `parser.cpp`, syntax-directed)

| Error | Rule |
|---|---|
| 81 / 82 | Identifier not declared / declared twice in one scope (including duplicate parameters) |
| 85 | Assignment (or `read`) target is not a variable or ref parameter (constants, FOR variables, routines) |
| 87 / 88 | RETURN value type vs. function type (including `return;` in a function); RETURN with a value in the main program or a procedure |
| 89 | EXIT outside a loop |
| 90 / 91 / 121 | Call of a non-procedure; procedure/program name used as a value; call of a non-function |
| 93 | Assignment type mismatch (integer → real allowed) |
| 97 / 98 / 99 | Argument count / type / kind (REF formal needs a variable) |
| 102 / 103 / 104 | ODD and `in` need integers; conditions must be boolean; ranges must be integer |
| 107 | Closing block name differs from the block's name |
| 109 | Function without a RETURN |
| 110 / 111 | Constant with no value / initial value of wrong type |
| 114 / 115 / 116 | Relational operand mismatch; `&` needs strings; arithmetic needs numbers |
| 119 | Exponentiation requires an integer exponent |
| 123 | Function with a REF parameter |

Errors are reported with line and position where available. Invalid expressions propagate an unknown type to minimize cascading semantic diagnostics.

## Scheme 2 Error Recovery (`parser.h/.cpp`)

Error recovery is integrated into the recursive-descent parser using grammar-based FIRST and FOLLOW sets and context-appropriate synchronization tokens.

* **FIRST sets** identify tokens that can begin a valid construct.
* **FOLLOW sets** identify tokens that can follow a construct and provide synchronization points.
* `test_and_skip()` checks the current token, reports a syntax error when appropriate, and skips unexpected tokens until a FIRST token, FOLLOW token, or EOF is encountered.

### Recovery behavior

| Recovery point | Parser behavior |
|---|---|
| FIRST token | Resume parsing within the current construct |
| FOLLOW token | Abandon the incomplete construct and return control to the caller |
| EOF | Terminate recovery safely without advancing beyond the input |

Synchronization tokens are preserved for the appropriate parser function to process.

Unlike fixed-delimiter error recovery, Scheme 2 uses the grammar to determine suitable continuation points.

All detected syntax errors remain recorded even when parsing successfully resumes.

## Integration with Semantic Analysis

* Subsequent valid constructs can continue through semantic analysis after syntax recovery.
* Invalid expressions propagate an unknown type to reduce misleading type errors.
* Semantic checks that depend on incomplete syntactic information are suppressed where appropriate.
* Scope cleanup maintains consistent symbol-table state during interrupted parsing.
* Independent semantic errors remain reportable.
* Normal scope exits continue to print all active symbol-table levels before removing the exiting scope.

## Tests

### Scanner and semantic regression tests

`tests/semantic/err_NNN_*.lille` – one deliberate error each (first line `-- EXPECT: NNN`); the suite checks that the expected error is reported.

`ok_*.lille` and the provided `program1..9` must give 0 errors and print the symbol table.

`tests/semantic/ok_nested_scopes_and_shadowing.expected_output.txt` is the reference output for the nested-scope demonstration.

### Exponentiation regression tests

| Test file | Expected behavior |
|---|---|
| `err_119_non_integer_exponent.lille` | Reject a non-integer exponent |
| `ok_integer_exponents.lille` | Accept integer exponents with integer and real bases |

### Error recovery regression tests

The `tests/recovery/` directory contains additional tests for Scheme 2.

| Test file | Purpose |
|---|---|
| `first.lille` | Recovery using a FIRST token |
| `follow.lille` | Recovery using a FOLLOW token |
| `multiple.lille` | Multiple independent syntax errors |
| `eof.lille` | Safe recovery at end of input |
| `mixed.lille` | Integration of syntax recovery and semantic analysis |
| `feedback_mixed.lille` | Lexical error, missing LOOP recovery, and later READ/WRITELN semantic checks |
| `missing_is.lille` | Missing IS after a procedure header resumes at the block (FOLLOW of the header) |
| `missing_colon.lille` | Missing colon in a declaration keeps the declared names, so no false "not declared" errors |
| `handout_example.lille` | The handout's comment example: missing `;` before END is a syntax error, and the undeclared `a` is still reported |

## Rules from the lille handout (completed compiler)

* Predefined functions: `real2int`, `int2real`, `int2string` and `real2string`, each taking an integer or real (ARITH) argument (`id_table::declare_builtins()`).
* `eof` is a BOOLEAN primary, so `while not eof loop` is accepted.
* `return;` is allowed in the main program and in procedures; a function must return a value.
* A `value` parameter may be assigned inside a procedure; function parameters are read-only (`parser::modifiable()`).
* Pragmas are handled by the scanner (`scanner::parse_pragma()`): `error_limit(n)` aborts after n errors, `trace(v)` / `untrace(v)` mark a declared variable (shown as `traced` in the symbol table), and `debug(on|off)` traces all variables. A malformed pragma gives one error and is skipped.
* `./compiler -l file` writes `file.lis`: every source line numbered, each error under its line with a caret at its position.

| Test file | Purpose |
|---|---|
| `tests/semantic/ok_handout_rules.lille` | Predefined functions, `eof`, `return;`, value-parameter assignment and valid pragmas: 0 errors |
| `tests/semantic/err_085c_assign_function_value_param.lille` | Function parameters are read-only |
| `tests/semantic/err_087b_bare_return_in_function.lille` | `return;` in a function: one error, not two |
| `tests/semantic/err_098b_int2string_of_string.lille` | Predefined functions reject a string argument |
| `tests/pragma_errors.lil` | Seven malformed pragmas, exactly one error each |
| `tests/pragma_error_limit.lil` | `error_limit(2)` stops after two errors |

## Running individual tests

### Valid program with nested scopes

```bash
./compiler tests/semantic/ok_nested_scopes_and_shadowing.lille
```

### Semantic error

```bash
./compiler tests/semantic/err_093_assign_type_mismatch.lille
```

### Multiple independent syntax errors

```bash
./compiler tests/recovery/multiple.lille
```

### EOF error recovery

```bash
./compiler tests/recovery/eof.lille
```

### FIRST-based recovery

```bash
./compiler tests/recovery/first.lille
```

### FOLLOW-based recovery

```bash
./compiler tests/recovery/follow.lille
```

### Combined syntax and semantic errors

```bash
./compiler tests/recovery/mixed.lille
```

## Development history

The compiler was developed incrementally through the following stages:

1. Scanner implementation and lexical error detection.
2. Recursive-descent parser implementation.
3. Static semantic analysis and array-of-BSTs symbol table.
4. Scope management improvements for interrupted constructs.
5. Exponentiation type-checking corrections.
6. Scheme 2 error recovery using FIRST and FOLLOW sets.
7. Additional error recovery test cases.
8. Automated regression testing and final documentation.

## Assumptions and limitations

* The predefined function list is in `id_table::declare_builtins()` (one line per function) and follows the lille handout.
* FOR loop variables are read-only (error 85 on assignment), following the wording of error 85.
* Syntax recovery attempts to preserve subsequent valid constructs; perfect recovery from every malformed token sequence is not guaranteed.
* Advanced semantic error recovery is outside the required project scope.
* Optional PAL code generation is not part of this required compiler submission.

## Acknowledgements

* CSC-4510 Compiler Starter Code.
* Lille grammar and static semantics documentation.
* Course lectures on Scanner, Parser, FIRST and FOLLOW sets, Semantic Analysis, and Error Detection and Recovery.
