# Lille Compiler – Completed Compiler with Code Generation (CSC-4510)

Student: **Shlok Jain**

Semester: **Fall 2026**

## Project overview

The completed Lille compiler integrates all four required compiler components:

* Scanner – token recognition, lexical error detection, and token attributes.
* Parser – recursive-descent parsing based on the Lille grammar.
* Semantic Analysis – syntax-directed static semantic checking and scope management.
* Error Recovery – Scheme 2 using grammar-based FIRST and FOLLOW sets.
* Code Generation (optional bonus) – PAL code for the PAL machine interpreter. See [Code generation](#code-generation-optional-bonus).

The required compiler, before code generation was added, is preserved at commit `e9f4ef5` ("Document lille handout rules and new tests in README").

## Build and run

```bash
cd "Compiler starter kit"
make clean
make
./compiler tests/semantic/ok_nested_scopes_and_shadowing.lille
make test
```

* `make` builds the compiler executable and the PAL machine (`./pal`, from `../PAL`). The makefile uses `CXX`, `CXXFLAGS` and `OBJS` variables, and every object file lists all the headers it depends on, so only what changed is rebuilt.
* `make test` runs the automated regression suite (`tests/run_tests.sh`), including the code generation tests.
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

## Code generation (optional bonus)

### Compile and run a program

```bash
cd "Compiler starter kit"
make
./compiler tests/codegen/cg03_loops.lille      # writes tests/codegen/cg03_loops.pal
./pal tests/codegen/cg03_loops.pal             # runs it on the PAL machine (type 3 and 7 when asked)
```

* The PAL file is named after the source file (`x.lille` gives `x.pal`), or use `-o name.pal`.
* The PAL file is written **only when there are no lexical, syntax or semantic errors**. Otherwise the compiler prints `No PAL code generated because errors were found.` and removes an old PAL file of the same name, so PAL code from an invalid program is never presented as executable output.
* Running `./compiler program4` writes `program4.pal` over the provided reference file in this folder; the reference copies are also in `../PAL`.

### How it works

* **One pass.** The parser drives the generator (syntax-directed translation). As soon as a construct has been parsed and type checked, the parser emits its PAL instructions through `code_gen` (`code_gen.h/.cpp`). Look for comments starting with `PAL:` in `parser.cpp`.
* **`code_gen`** stores the instructions, returns each instruction's address, back-patches forward jumps (`patch`) and writes the `.pal` file. Addresses 1 to 13 are the jump over the predefined functions and their code, the same as in the sample `.pal` files.
* **Symbol table.** Every entry also records its run-time location (`id_table::set_location` / `location`): frame level and displacement for variables and parameters, frame level of the body and code address for procedures and functions.
* **Frames.** The main program is frame level 1, a routine declared in it level 2, and so on. Parameters take displacements 0, 1, ...; then local variables; then FOR-loop cells. A variable is reached with `LDV/STO (current level - its level) displacement`.
* **Constants** take no storage; their value is put straight into the code (`LCI`, `LCR`, `LCS`, or `OPR 17/18`).
* **Expressions** are emitted in postfix order: left operand, right operand, then `OPR`. If one operand is real and the other integer, the integer is converted with `OPR 25` (PAL needs both operands of the same type).
* **Assignment**: expression, then `STO`. A REF parameter holds an address, so it is written with `LDV` + `STI` and read with `LDV` + `LDI`.
* **Calls**: `MST` (level difference to the routine's declaration), the actuals (a value, or an address with `LDA` for a REF formal), then `CAL`. Procedures end with `OPR 0`, functions return with `OPR 1`.
* **IF / WHILE / LOOP / FOR / EXIT** use `JIF` and `JMP` with back-patched addresses. The PAL machine's `JIF` does not pop the condition, so the generator drops it (`OPR 24`) on both paths; without that, a long loop would overflow the PAL stack.
* **FOR** keeps its counter and final value in two cells of the current frame, tests `<=` (or `>=` for REVERSE), and steps by 1.
* **Pragmas trace and debug.** `pragma trace(v)` makes every assignment to `v` and every READ into `v` that is compiled after it also print `trace: V = value`; `untrace(v)` stops it. `debug(on)` does this for every variable and parameter, and `debug(off)` stops it except for variables named in `trace(v)`. The scanner records the pragma in the symbol table as it reads it, and the parser checks the flag (`id_table::is_traced`) each time it generates a store or a read.
* **A function that reaches its end without RETURN** writes a run-time error message, raises PAL signal 2 ("no return in function") and stops, as the handout allows: "your compiler is free to delay detection ... until run-time".
* **Corrections for two PAL machine behaviours.** `OPR 9` (odd) is false for every negative number, so `odd n` is generated as `odd ((n - (n / 2) * 2) ** 2)` in PAL form, which is right for any sign. `OPR 7` (power) ignores a negative exponent, so `x ** e` with a non-literal exponent tests the sign at run time and computes `1 / (x ** -e)` when it is negative.

### Code generation tests (`tests/codegen`)

| Test | What it covers |
|---|---|
| `cg01_expressions` | arithmetic and precedence, unary minus, `**`, integer/real mixing, constants, `&`, the four predefined functions |
| `cg02_conditions` | relational operators, `and`/`or`/`not`, `odd`, `in`, boolean variables and constants, IF / ELSIF / ELSE |
| `cg03_loops` | WHILE, LOOP with EXIT WHEN, FOR and FOR REVERSE with variable bounds, nested loops, EXIT from FOR, a 5000-iteration loop |
| `cg04_procedures` | VALUE and REF parameters, nested procedures using outer variables, REF passed on to REF, READ into a REF parameter, RETURN from a procedure |
| `cg05_functions` | recursion (`fact`, `fib`), a function without parameters, real results from integer expressions, nested calls, RETURN inside a loop |
| `cg06_rejected` | a program with a semantic error: no PAL file may be written |
| `cg07_corrections` | `odd` of negative numbers, `**` with negative exponents (integer and real bases) |
| `cg08_trace` | `pragma trace`, `untrace`, `debug(on)`, `debug(off)`: traced assignments, READ, a REF parameter, a boolean |

`make test` compiles each test, runs the PAL on the PAL machine with the `.in` file as input, and compares the output with the `.expected` file. It also checks that the PAL generated for `program1` to `program9` produces exactly the same output as the provided reference `.pal` files.

### Known limitations of code generation

* PAL strings are delimited by single quotes, and pal.pdf states that a single quote inside a string is not permitted; the PAL machine has no escape for it. A `'` in a Lille string (legal in Lille) is therefore printed as a backquote, and the compiler prints a warning naming the string. This is the only case where the output can differ from the Lille program.
* Comparing two strings is rejected as semantic error 128. The lille type rules allow relational operators only on ARITH or BOOLEAN operands, and the PAL machine's comparisons reject strings too, so no program that compiles can fail on a string comparison when it runs.
* An integer raised to a negative power uses integer division (`2 ** -2` is `1 / 4` = 0).
* `and` and `or` evaluate both operands (no short-circuit evaluation).
* `eof` becomes true only once the PAL machine has tried to read past the end of the input. A `while not eof loop read x; ... end loop` therefore works when the input does not end with a newline; with a final newline the last value is processed twice.
* Trace output goes to the current output line; if the program has written part of a line, the trace text continues that line.
* If a function reaches its end without RETURN (possible only when every RETURN is inside a branch), the program stops with a run-time message.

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
9. Code generation (bonus): `code_gen` class, run-time locations in the symbol table, PAL generation in the parser, code generation tests.

## Assumptions and limitations

* The predefined function list is in `id_table::declare_builtins()` (one line per function) and follows the lille handout.
* FOR loop variables are read-only (error 85 on assignment), following the wording of error 85.
* Syntax recovery attempts to preserve subsequent valid constructs; perfect recovery from every malformed token sequence is not guaranteed.
* Advanced semantic error recovery is outside the required project scope.
* Code generation limitations are listed in [Known limitations of code generation](#known-limitations-of-code-generation).

## Acknowledgements

* CSC-4510 Compiler Starter Code.
* Lille grammar and static semantics documentation.
* Course lectures on Scanner, Parser, FIRST and FOLLOW sets, Semantic Analysis, Error Detection and Recovery, and Code Generation.
* The PAL machine interpreter and sample PAL programs (`PAL/`), unchanged.
