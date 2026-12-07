/*
 * code_gen.cpp - PAL code generator for the Lille compiler.
 *
 * Student : Shlok Jain
 * Course  : CSC-4510
 * Code Generation phase (optional bonus).
 * AI-assisted implementation; review and attribution per course syllabus.
 *
 * Stores the PAL program as it is generated and writes it to a .pal file.
 * See code_gen.h for the overall design.
 */
#include "code_gen.h"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

using namespace std;

// The generated program always starts the same way: jump over the predefined
// functions, then their code. User code is appended after them.
code_gen::code_gen() {
	emit_predefined_functions();
}

// Addresses 1 to 13. Each predefined function receives its argument as
// parameter 0 of its own frame, converts it with one OPR, and returns it.
// The parser converts an argument to the type the OPR needs before the call
// (an integer passed to real2string is turned into a real first).
void code_gen::emit_predefined_functions() {
	emit("JMP", 0, 14, "Jump over the predefined functions.");
	emit("LDV", 0, 0, "int2real: load argument.");
	emit_opr(op_int2real, "int2real: convert integer to real.");
	emit_opr(op_func_return, "int2real: return.");
	emit("LDV", 0, 0, "real2int: load argument.");
	emit_opr(op_real2int, "real2int: convert real to integer.");
	emit_opr(op_func_return, "real2int: return.");
	emit("LDV", 0, 0, "int2string: load argument.");
	emit_opr(op_int2string, "int2string: convert integer to string.");
	emit_opr(op_func_return, "int2string: return.");
	emit("LDV", 0, 0, "real2string: load argument.");
	emit_opr(op_real2string, "real2string: convert real to string.");
	emit_opr(op_func_return, "real2string: return.");
}

int code_gen::emit(const string& op, int level, int operand, const string& comment) {
	code.push_back({op, level, to_string(operand), comment});
	return static_cast<int>(code.size());   // PAL addresses start at 1
}

int code_gen::emit_real(double value, const string& comment) {
	// Enough digits to keep a float exactly; exponent notation is used for very
	// large or very small values, which the PAL machine reads correctly.
	ostringstream text;
	text << setprecision(9) << value;
	code.push_back({"LCR", 0, text.str(), comment});
	return static_cast<int>(code.size());
}

int code_gen::emit_string(const string& value, const string& comment) {
	// PAL strings are delimited by single quotes and cannot contain one.
	// This is a PAL limitation, so the quote is replaced and the user is told.
	string text = value;
	for (char& c : text) {
		if (c == '\'') {
			c = '`';
			cerr << "Warning: PAL strings cannot contain ' so it was replaced by ` in \"" << value << "\"." << endl;
		}
	}
	code.push_back({"LCS", 0, "'" + text + "'", comment});
	return static_cast<int>(code.size());
}

int code_gen::emit_opr(operation op, const string& comment) {
	return emit("OPR", 0, op, comment);
}

// Back-patching: the instruction at 'address' was emitted before its operand
// was known (a forward jump, or the INC that reserves a frame whose size is
// only known at the end of the block). Fill the operand in now.
void code_gen::patch(int address, int target) {
	if (address >= 1 && address <= static_cast<int>(code.size()))
		code[address - 1].operand = to_string(target);
}

int code_gen::next_address() const { return static_cast<int>(code.size()) + 1; }

int code_gen::size() const { return static_cast<int>(code.size()); }

// One instruction per line, columns lined up like the sample .pal files:
//   JMP  0      14           (1) Jump over the predefined functions.
bool code_gen::write(const string& filename) const {
	ofstream out(filename);
	if (!out) return false;
	for (size_t i = 0; i < code.size(); ++i) {
		const instruction& in = code[i];
		string operand = in.operand;
		if (operand.size() < 12) operand += string(12 - operand.size(), ' ');
		out << left << setw(5) << in.op << setw(7) << in.level << operand << " (" << i + 1 << ") " << in.comment << '\n';
	}
	return static_cast<bool>(out);
}
