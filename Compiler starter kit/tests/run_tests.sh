#!/bin/sh
# run_tests.sh - regression tests for scanner, parser, semantics and Scheme 2 recovery.
# Student : Shlok Jain   Course : CSC-4510
#
#   1. Lexical regression checks (original tests).
#   2. Every tests/semantic/err_*.lille program must report EXACTLY ONE error and it
#      must match the message for the code on its first line ("-- EXPECT: nn").
#   3. Every tests/semantic/ok_*.lille program and every provided sample (program1..9)
#      must compile with 0 errors AND print the symbol table on each scope exit.
#   4. Symbol-table printout is checked: scope headings, inorder (alphabetical) names.
#   5. Scheme 2 recovery, number literals, pragmas and the -l listing file.
#   9. Code generation: the generated PAL for tests/codegen/*.lille runs on the
#      PAL machine and prints exactly tests/codegen/*.expected; the generated
#      PAL for program1..9 behaves exactly like the provided reference .pal;
#      and no PAL file is written for a program with errors.
set -u
cd "$(dirname "$0")/.."
make clean >/dev/null 2>&1
make >/dev/null 2>&1 || { echo "BUILD FAILED"; exit 1; }
fail=0
bad() { echo "FAIL: $1"; fail=$((fail+1)); }
# Sections 1 to 8 only check compiler messages, so the PAL code they generate
# goes to a scratch file (this also keeps the provided program1..9.pal intact).
scratch=$(mktemp -d)
compile() { ./compiler -o "$scratch/out.pal" "$@"; }

# ---- 1. lexical regressions -------------------------------------------------
out=$(compile tests/literal_regressions.lil 2>&1)
[ "$(printf '%s\n' "$out" | grep -c '^Lexical error (')" -eq 5 ] || bad "literal regressions (expected 5 lexical diagnostics)"
printf '%s\n' "$out" | grep -q 'range symbol' && bad "malformed number misreported as range symbol"
printf '%s\n' "$out" | grep -Fq ': Empty string literals are not allowed in Lille.' || bad "missing empty string diagnostic"
echo "lexical regressions checked"

# ---- 1b. number literals: exact message for every bad literal, none for good ones
out=$(compile tests/invalid_numbers.lil 2>&1)
[ "$(printf '%s\n' "$out" | grep -c '^Lexical error (')" -eq 12 ] || bad "invalid_numbers : expected exactly 12 lexical errors"
printf '%s\n' "$out" | grep -q '^\(Syntax\|Semantic\) error (' && bad "invalid_numbers : a bad literal caused a syntax or semantic error"
expect_line() {   # $1 = line number, $2 = message that must be reported on that line
	printf '%s\n' "$out" | grep "^Lexical error (line $1," | grep -Fq ": $2" || bad "invalid_numbers line $1 : expected '$2'"
}
expect_line 7  "Real number must have digits after the dot/period."
expect_line 8  "Must have digits after exponent symbol."
expect_line 9  "Must have digits after exponent symbol."
expect_line 10 "Must have digits after exponent symbol."
expect_line 11 "Exponent must have an explicit sign (+ or -) after E."
expect_line 12 "Exponent must have an explicit sign (+ or -) after E."
expect_line 13 "An integer can only have a positive exponent."
expect_line 14 "Integer number too large or malformed."
expect_line 15 "Integer number too large or malformed."
expect_line 16 "Integer number too large or malformed."
expect_line 17 "Floating point number too large or malformed."
expect_line 18 "Floating point number too large or malformed."
printf '%s\n' "$out" | grep -q 'Too many digits in the exponent' && bad "invalid_numbers : exponent length must not be limited"
out=$(compile tests/valid_numbers.lil 2>&1)
printf '%s\n' "$out" | grep -q ' 0 errors found' || bad "valid_numbers : expected 0 errors (long exponents are valid)"
echo "number literal tests checked"

semantic_message() {
	sed -n "s/^$1 //p" tests/semantic/expected_messages.txt
}

# ---- 2. semantic error programs ---------------------------------------------
for f in tests/semantic/err_*.lille; do
	expect=$(sed -n '1s/.*EXPECT: *\([0-9]*\).*/\1/p' "$f")
	out=$(compile "$f" 2>&1)
	message=$(semantic_message "$expect")
	count=$(printf '%s\n' "$out" | grep -c '^[[:alpha:]]* error (')
	[ -n "$message" ] && printf '%s\n' "$out" | grep "^Semantic error (" | grep -Fq ": $message" || bad "$f : expected semantic diagnostic for code $expect"
	printf '%s\n' "$out" | grep -q 'Error #' && bad "$f : printed a diagnostic number"
	[ "$count" -eq 1 ] || bad "$f : expected exactly 1 error, got $count"
done
echo "semantic error programs checked"

# ---- 3. valid programs: zero errors + symbol table printed -------------------
for f in tests/semantic/ok_*.lille tests/semantic/../../program[1-9]; do
	out=$(compile "$f" 2>&1)
	printf '%s\n' "$out" | grep -q ' 0 errors found' || bad "$f : expected 0 errors"
	printf '%s\n' "$out" | grep -q 'SYMBOL TABLE' || bad "$f : no symbol table printed"
done
echo "valid programs checked"

# ---- 4. symbol-table content ------------------------------------------------
out=$(compile tests/semantic/ok_nested_scopes_and_shadowing.lille 2>&1)
printf '%s\n' "$out" | grep -q 'EXITING SCOPE LEVEL 3' || bad "no level-3 (nested routine) exit printout"
printf '%s\n' "$out" | grep -q 'Scope level 2   <-- scope being exited' || bad "exiting scope not marked"
# the FOR-loop variable must appear when its scope exits...
printf '%s\n' "$out" | grep -q 'FOR_IDENT' || bad "FOR_IDENT not shown"
# ...and must NOT survive into the table printed after the loop scope is gone
last_l1=$(printf '%s\n' "$out" | awk '/EXITING SCOPE LEVEL 1/{f=1} f' )
printf '%s\n' "$last_l1" | grep -q 'FOR_IDENT' && bad "for variable leaked after its scope exited"
# inorder traversal => names alphabetical inside a scope (level 1 of the final table)
names=$(printf '%s\n' "$last_l1" | awk '/^Scope level 1/{f=1;next} /^Scope level|^===/{f=0} f && NF && $1!="NAME"{print $1}' | head -20)
sorted=$(printf '%s\n' "$names" | sort)
[ "$names" = "$sorted" ] || bad "BST inorder traversal not alphabetical"
echo "symbol table output checked"

# ---- 5. Scheme 2: both recovery paths, multiple errors, EOF, mixed errors ----
for case_name in first follow multiple eof mixed; do
    # Python supplies a portable watchdog (including macOS, which lacks timeout).
    out=$(python3 -c 'import subprocess,sys; p=subprocess.run(["./compiler","-o",sys.argv[2],sys.argv[1]],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=5); print(p.stdout)' "tests/recovery/$case_name.lille" "$scratch/out.pal" 2>&1)
    case "$case_name" in multiple|mixed) expected=2 ;; *) expected=1 ;; esac
    printf '%s\n' "$out" | grep -q " $expected errors found" || bad "$case_name : expected $expected errors and completion"
    case "$case_name" in
        first) printf '%s\n' "$out" | grep -q 'found Colon_sym' || bad "FIRST diagnostic" ;;
        follow) printf '%s\n' "$out" | grep -q 'found Semicolon_sym' || bad "FOLLOW diagnostic" ;;
        multiple) [ "$(printf '%s\n' "$out" | grep -c '^Syntax error (')" -eq 2 ] || bad "multiple independent syntax errors" ;;
        eof) printf '%s\n' "$out" | grep -q 'found End_of_program' || bad "EOF diagnostic" ;;
        mixed) printf '%s\n' "$out" | grep "^Semantic error (" | grep -Fq ": $(semantic_message 93)" || bad "later independent semantic error" ;;
    esac
done
echo "Scheme 2 recovery regressions checked"

# ---- 6. Earlier grading feedback with syntax recovery -----------------------
out=$(python3 -c 'import subprocess,sys; r=subprocess.run(["./compiler","-o",sys.argv[2],sys.argv[1]],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=5); print(r.stdout,end=""); sys.exit(r.returncode)' tests/recovery/feedback_mixed.lille "$scratch/out.pal" 2>&1) || bad "feedback_mixed did not complete normally"
printf '%s\n' "$out" | grep -q ' 4 errors found' || bad "feedback_mixed expected exactly four errors"
printf '%s\n' "$out" | grep '^Lexical error (' | grep -Fq 'Floating point number too large or malformed.' || bad "feedback_mixed malformed decimal diagnostic"
printf '%s\n' "$out" | grep '^Syntax error (' | grep -Fq 'expected Loop_sym; found Null_sym' || bad "feedback_mixed missing LOOP diagnostic"
printf '%s\n' "$out" | grep '^Semantic error (' | grep -Fq ": $(semantic_message 86)" || bad "feedback_mixed READ type diagnostic"
printf '%s\n' "$out" | grep '^Semantic error (' | grep -Fq ": $(semantic_message 84)" || bad "feedback_mixed WRITELN type diagnostic"
printf '%s\n' "$out" | grep -q 'EXITING SCOPE LEVEL 0' || bad "feedback_mixed did not finish the outer scope"
echo "mixed grading feedback regression checked"

# ---- 7. Header and declaration recovery without false semantic errors -------
for case_name in missing_is missing_colon; do
    out=$(compile "tests/recovery/$case_name.lille" 2>&1)
    printf '%s\n' "$out" | grep -q ' 1 errors found' || bad "$case_name : expected exactly one syntax error"
    printf '%s\n' "$out" | grep -q '^Semantic error (' && bad "$case_name : cascading semantic error"
    printf '%s\n' "$out" | grep -q 'EXITING SCOPE LEVEL 0' || bad "$case_name : did not finish the program"
done
echo "header and declaration recovery checked"

# ---- 8. Pragmas, listing file (lille handout: lexical rules (g) and (h)) ------
out=$(compile tests/pragma_errors.lil 2>&1)
[ "$(printf '%s\n' "$out" | grep -c '^Lexical error (')" -eq 7 ] || bad "pragma_errors : expected exactly 7 lexical errors (one per bad pragma)"
printf '%s\n' "$out" | grep -q '^\(Syntax\|Semantic\) error (' && bad "pragma_errors : a bad pragma caused a syntax or semantic error"
for msg in "A left parenthesis (() is expected." "Pragma ERROR_LIMIT requires a numeric argument." "ON or OFF expected." "Illegal pragma name." "Identifier not previously declared." "Variable name expected."; do
	printf '%s\n' "$out" | grep -Fq ": $msg" || bad "pragma_errors : missing '$msg'"
done
out=$(compile tests/pragma_error_limit.lil 2>&1)
[ "$(printf '%s\n' "$out" | grep -c ' error (')" -eq 2 ] || bad "pragma_error_limit : error_limit(2) must stop after 2 errors"
printf '%s\n' "$out" | grep -q 'Compilation aborted' || bad "pragma_error_limit : compilation was not aborted"
out=$(compile tests/semantic/ok_handout_rules.lille 2>&1)
printf '%s\n' "$out" | grep -q 'traced' || bad "ok_handout_rules : pragma trace(i) not shown in the symbol table"
rm -f tests/recovery/mixed.lis
compile -l tests/recovery/mixed.lille >/dev/null 2>&1
[ -f tests/recovery/mixed.lis ] || bad "listing : -l did not write tests/recovery/mixed.lis"
grep -q '^   5 ' tests/recovery/mixed.lis 2>/dev/null || bad "listing : numbered source lines missing"
grep -q '^\*\*\*\*' tests/recovery/mixed.lis 2>/dev/null || bad "listing : errors are not listed under their lines"
rm -f tests/recovery/mixed.lis
out=$(compile tests/recovery/handout_example.lille 2>&1)
printf '%s\n' "$out" | grep -q '^Syntax error (line 4' || bad "handout_example : missing ';' before END not reported"
printf '%s\n' "$out" | grep '^Semantic error (line 3' | grep -Fq "$(semantic_message 81)" || bad "handout_example : undeclared a not reported"
echo "pragmas and listing checked"

# ---- 9. code generation ------------------------------------------------------
# program_output FILE.pal INPUT : run a PAL program and keep only what the
# program itself printed (the PAL machine adds a header and a timing line).
program_output() {
	./pal "$1" < "$2" 2>&1 | sed -n '/^----------------------$/,/^Execution completed/p' | sed '1,2d;$d'
}
for f in tests/codegen/cg*.lille; do
	name=${f%.lille}
	input=/dev/null; [ -f "$name.in" ] && input="$name.in"
	rm -f "$scratch/cg.pal"
	out=$(./compiler -o "$scratch/cg.pal" "$f" 2>&1)
	if [ -f "$name.expected" ]; then
		printf '%s\n' "$out" | grep -q ' 0 errors found' || bad "$f : expected 0 errors"
		[ -f "$scratch/cg.pal" ] || { bad "$f : no PAL file written"; continue; }
		program_output "$scratch/cg.pal" "$input" > "$scratch/actual"
		cmp -s "$scratch/actual" "$name.expected" || bad "$f : PAL output differs from $name.expected"
	else
		# A test without .expected is an invalid program: no PAL may be produced.
		printf '%s\n' "$out" | grep -q 'No PAL code generated' || bad "$f : invalid program was not rejected"
		[ -f "$scratch/cg.pal" ] && bad "$f : PAL file written for an invalid program"
	fi
done
printf '5\n7\n9\n0\n' > "$scratch/sample.in"
for i in 1 2 3 4 5 6 7 8 9; do
	./compiler -o "$scratch/mine.pal" program$i >/dev/null 2>&1
	program_output "$scratch/mine.pal" "$scratch/sample.in" > "$scratch/mine.out"
	program_output program$i.pal "$scratch/sample.in" > "$scratch/reference.out"
	[ -s "$scratch/reference.out" ] && cmp -s "$scratch/mine.out" "$scratch/reference.out" || bad "program$i : generated PAL does not behave like program$i.pal"
done
echo "code generation checked"

rm -f "$scratch"/*; rmdir "$scratch"
if [ "$fail" -eq 0 ]; then echo "ALL TESTS PASSED"; else echo "$fail TEST(S) FAILED"; exit 1; fi
