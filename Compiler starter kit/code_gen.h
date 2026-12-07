/*
 * code_gen.h - PAL code generator for the Lille compiler.
 *
 * Student : Shlok Jain
 * Course  : CSC-4510
 * Code Generation phase (optional bonus).
 * AI-assisted implementation; review and attribution per course syllabus.
 *
 * The parser drives code generation in the same pass that does syntax and
 * semantic analysis (syntax-directed translation). Each time a construct has
 * been recognised and type checked, the parser asks this class to append the
 * matching PAL instructions.
 *
 * This class only stores and writes instructions:
 *   - emit() appends one instruction and returns its address, so the parser
 *     can come back to it later.
 *   - A jump whose target is not known yet (forward jump) is emitted with a
 *     placeholder address and fixed up with patch() once the target is known.
 *   - write() saves the program to a .pal file, one instruction per line, in
 *     the format the PAL machine reads: OPCODE LEVEL OPERAND (n) comment
 *
 * PAL addresses start at 1. Address 1 jumps over the four predefined
 * functions (addresses 2 to 13), exactly as in the sample .pal files, so
 * user code starts at address 14.
 */
#ifndef CODE_GEN_H_
#define CODE_GEN_H_

#include <string>
#include <vector>

class code_gen {
public:
	// Addresses of the predefined functions' code (same as the sample .pal files).
	static constexpr int INT2REAL_ADDRESS = 2;
	static constexpr int REAL2INT_ADDRESS = 5;
	static constexpr int INT2STRING_ADDRESS = 8;
	static constexpr int REAL2STRING_ADDRESS = 11;

	// OPR operation numbers used by the generator (see pal.pdf).
	enum operation {
		op_proc_return = 0, op_func_return = 1, op_negate = 2, op_add = 3, op_sub = 4,
		op_mul = 5, op_div = 6, op_power = 7, op_concat = 8, op_odd = 9,
		op_eq = 10, op_ne = 11, op_lt = 12, op_ge = 13, op_gt = 14, op_le = 15,
		op_not = 16, op_true = 17, op_false = 18, op_eof = 19, op_write = 20,
		op_newline = 21, op_swap = 22, op_dup = 23, op_drop = 24,
		op_int2real = 25, op_real2int = 26, op_int2string = 27, op_real2string = 28,
		op_and = 29, op_or = 30
	};

	code_gen();

	int emit(const std::string& op, int level, int operand, const std::string& comment);
	int emit_real(double value, const std::string& comment);           // LCR 0 value
	int emit_string(const std::string& value, const std::string& comment); // LCS 0 'value'
	int emit_opr(operation op, const std::string& comment);             // OPR 0 op

	void patch(int address, int target);    // set the operand (jump target / INC size) of an earlier instruction
	int next_address() const;               // address the next emitted instruction will get

	bool write(const std::string& filename) const;   // save as a PAL program file
	int size() const;

private:
	struct instruction {
		std::string op;
		int level;
		std::string operand;   // kept as text: an integer, a real, or a quoted string
		std::string comment;
	};
	std::vector<instruction> code;   // code[0] is PAL address 1

	void emit_predefined_functions();
};

#endif
