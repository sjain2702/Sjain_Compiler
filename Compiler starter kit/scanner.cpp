/*
 * scanner.cpp
 *
 * Written:            1 June 2020
 * Last modified:      1 June 2023
 *      Author: Michael Oudshoorn
 *
 * Student : Shlok Jain
 * Course  : CSC-4510
 * Scanner phase work (literal/number diagnostics etc.), unchanged by the Semantic Analysis phase, which is integrated through the parser and id_table.
 * Error Recovery phase: exponents no longer have a digit-count limit. A number is
 * rejected only when its VALUE does not fit (66 for reals, 68 for integers), and a
 * missing exponent sign gets its own message (127).
 * Completed Compiler: parse_pragma() implements error_limit, trace, untrace
 * and debug(on/off), and a malformed pragma reports one error, not a chain.
 */


#include <iostream>
#include <fstream>
#include <filesystem>
#include <string>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cfloat>
#include <climits>
#include <algorithm>

#include "symbol.h"
#include "error_handler.h"
#include "token.h"
#include "scanner.h"
#include "lille_exception.h"

using namespace std;


scanner::scanner()
{
	pos_on_line = -1;	// Nothing read from the input buffer yet.
	line_number = 0;
	eoln_flag = true;	// assume end of line is true before reading anything from the input buffer.
	eof_flag = false;
	input_buffer = "";
	next_char = end_marker;
	current_symbol = new symbol();
	current_token = new token();
	current_line_number = 0;
	current_pos_on_line = 0;
	current_integer_value = 0;
	current_real_value = 0.0;
	current_string_value = "";
	current_identifier_name = "";	
	error = NULL;		// specified by public constructor
	id_tab = NULL;		// specified by public constructor
}


scanner::scanner(string source_filename, id_table* id_t, error_handler* e) : scanner::scanner()
// Open source file. Raise exception if it is not present.
{
	id_tab = id_t;
	error = e;
	if (filesystem::exists(source_filename))		// Check file exists
		source_file.open(source_filename);          // Open default file for reading.
	else
	{
		cerr << "Source code file not found." << endl;
		throw lille_exception("Source code file not found.");
	}
	get_line();
}


int error_message(symbol::symbol_type s)
// Error message associated with symbol s in scanner. This is used so that we have consistency in the error message returned.
{
	switch (s) {
	case symbol::identifier:
		return 0;
		break;
	case symbol::strng:
		return 1;
		break;
	case symbol::real_num:
		return 2;
		break;
	case symbol::integer:
		return 3;
		break;
	case symbol::end_of_program:
		return 4;
		break;
	case symbol::semicolon_sym:
		return 5;
		break;
	case symbol::colon_sym:
		return 6;
		break;
	case symbol::comma_sym:
		return 7;
		break;
	case symbol::equals_sym:
		return 8;
		break;
	case symbol::not_equals_sym:
		return 9;
		break;
	case symbol::less_than_sym:
		return 10;
		break;
	case symbol::greater_than_sym:
		return 11;
		break;
	case symbol::less_or_equal_sym:
		return 12;
		break;
	case symbol::greater_or_equal_sym:
		return 13;
		break;
	case symbol::plus_sym:
		return 14;
		break;
	case symbol::minus_sym:
		return 15;
		break;
	case symbol::slash_sym:
		return 16;
		break;
	case symbol::asterisk_sym:
		return 17;
		break;
	case symbol::power_sym:
		return 18;
		break;
	case symbol::ampersand_sym:
		return 19;
		break;
	case symbol::left_paren_sym:
		return 20;
		break;
	case symbol::right_paren_sym:
		return 21;
		break;
	case symbol::range_sym:
		return 22;
		break;
	case symbol::becomes_sym:
		return 23;
		break;
	case symbol::and_sym:
		return 24;
		break;
	case symbol::begin_sym:
		return 25;
		break;
	case symbol::boolean_sym:
		return 26;
		break;
	case symbol::constant_sym:
		return 27;
		break;
	case symbol::else_sym:
		return 28;
		break;
	case symbol::elsif_sym:
		return 29;
		break;
	case symbol::end_sym:
		return 30;
		break;
	case symbol::eof_sym:
		return 31;
		break;
	case symbol::exit_sym:
		return 32;
		break;
	case symbol::false_sym:
		return 33;
		break;
	case symbol::for_sym:
		return 34;
		break;
	case symbol::function_sym:
		return 35;
		break;
	case symbol::if_sym:
		return 36;
		break;
	case symbol::in_sym:
		return 37;
		break;
	case symbol::integer_sym:
		return 38;
		break;
	case symbol::is_sym:
		return 39;
		break;
	case symbol::loop_sym:
		return 40;
		break;
	case symbol::not_sym:
		return 41;
		break;
	case symbol::null_sym:
		return 42;
		break;
	case symbol::odd_sym:
		return 43;
		break;
	case symbol::or_sym:
		return 44;
		break;
	case symbol::pragma_sym:
		return 45;
		break;
	case symbol::procedure_sym:
		return 46;
		break;
	case symbol::program_sym:
		return 47;
		break;
	case symbol::read_sym:
		return 48;
		break;
	case symbol::real_sym:
		return 49;
		break;
	case symbol::ref_sym:
		return 50;
		break;
	case symbol::return_sym:
		return 51;
		break;
	case symbol::reverse_sym:
		return 52;
		break;
	case symbol::string_sym:
		return 53;
		break;
	case symbol::then_sym:
		return 54;
		break;
	case symbol::true_sym:
		return 55;
		break;
	case symbol::value_sym:
		return 56;
		break;
	case symbol::when_sym:
		return 57;
		break;
	case symbol::while_sym:
		return 58;
		break;
	case symbol::write_sym:
		return 59;
		break;
	case symbol::writeln_sym:
		return 60;
		break;
	default:
		throw lille_exception("Unexpected symbol passed to Error_Message inside Scanner.");
		break;
	}
}


void scanner::get_char()
{
	// gets the next character from the input stream. Checks for end of line and end of file.

	if ((pos_on_line + 1) < input_buffer.length())
	{
		pos_on_line++;
		next_char = input_buffer.at(pos_on_line);
		eoln_flag = false;
	}
	else
		fill_buffer();
}


char scanner::following_char()
{
	// return the character after next_char;
	//if (pos_on_line < (input_buffer.length()-1))
	if ((!eof_flag) and ((pos_on_line + 1) < input_buffer.length()))
		return input_buffer.at(pos_on_line + 1);
	else
		return end_marker;;
}


void scanner::get_line()
{
	if (!source_file.eof())
	{
		getline(source_file, input_buffer);
		line_number++;
	}
	else
	{
		eof_flag = true;
		input_buffer = "";
	}

	if (debugging)
	{
		cout << "In GET_LINE " << line_number << ":  >" << input_buffer << "<" << endl;
	}
}


void scanner::fill_buffer()
// Routine to fill the buffer, i.e., read a line from the source file.
{
	pos_on_line = -1;
	get_line();
	eoln_flag = true;			// indicates end of previous line was encountered. Acts as a token delimiter.
	next_char = end_marker;
}



token* scanner::get_token()
// Get the current token from the input stream. It is held in the private variable current_token.
{
	//skip whitespace and comments to find start of next token.
	while ((!eof_flag) and ((next_char <= ' ') or ((next_char == '-') and (following_char() == '-'))))
	{
		// skip whitespace
		while ((!eof_flag) and (next_char <= ' '))
		{
			get_char();
		}

		// skip comments
		while ((!eof_flag) and ((next_char == '-') and (following_char() == '-')))
			fill_buffer();	// discard the rest of the line
	}

	// initialize variables to record token identified and its current location in the source file;
	current_symbol = new symbol(symbol::end_of_program);	// This is the token returned if at end of file.

	current_line_number = line_number;
	current_pos_on_line = pos_on_line;


	if (!eof_flag)	// If not at end of file
	{
		if (isalpha(next_char))
			scan_alpha();
		else if (isdigit(next_char))
			scan_digit();
		else
			scan_special_symbol();

		switch (current_symbol->get_sym())
		{
		case symbol::identifier:
			current_token = new token(new symbol(symbol::identifier), current_line_number, current_pos_on_line);
			current_token->set_identifier_value(current_identifier_name);
			break;
		case symbol::strng:
			current_token = new token(new symbol(symbol::strng), current_line_number, current_pos_on_line);
			current_token->set_string_value(current_string_value);
			break;
		case symbol::integer:
			current_token = new token(new symbol(symbol::integer), current_line_number, current_pos_on_line);
			current_token->set_integer_value(current_integer_value);
			break;
		case symbol::real_num:
			current_token = new token(new symbol(symbol::real_num), current_line_number, current_pos_on_line);
			current_token->set_real_value(current_real_value);
			break;
		case symbol::pragma_sym:		// pragmas are handled by the scanner not the parser
			parse_pragma();				// pragma can appear anywhere in the code.
			break;
		default:
			current_token = new token(current_symbol, current_line_number, current_pos_on_line);
		}
	}
	else
	{
		// At eof. Set token to end_of_program to indicate end of input.
		current_token = new token(new symbol(symbol::end_of_program), line_number, pos_on_line);
			// This is the token returned if at end of file.
			// The parser needs to process this to make sure that
			// there is no extraneous text after the end of the
			// code is processed.
	}

	if (debugging)
	{
		// display the token about to be returned.
		cout << "GET_TOKEN about to return... ";
		current_token->print_token();
	}

	return current_token;
}


void scanner::scan_string()
{
    	// Process a string. Need to ensure that a string begins and ends with a
    	// double quote and that the string is wholly contained on a single line in
    	// the source file. 2 adjacent double quote marks are interpreted as a single
    	// double quote character within the string.

	// On entry next_char is the opening double quote.
	//
	// IMPORTANT: scan_special_symbol() calls get_char() once after this function returns,
	// so on exit next_char must still be the LAST character belonging to the string
	// (normally the closing quote).  To make that work, and so we never read past the end
	// of the current line, we look ahead to check that another character exists on this
	// line before consuming it with get_char().

	bool terminated = false;		// true once the closing quote has been found.
	current_string_value = "";		// the contents of the string (without the delimiting quotes).

	while (!terminated)
	{
		// Is there another character on this line?  If not, we hit the end of the line
		// without finding the closing quote.  (Strings cannot span lines.)
		if ((pos_on_line + 1) >= (int)input_buffer.length())
			break;

		get_char();					// advance to the next character in the string.

		if (next_char == '"')
		{
			if (following_char() == '"')
			{
				// Two adjacent quotes ("") represent ONE quote character inside the string.
				current_string_value += '"';
				get_char();			// consume the second quote of the pair.
			}
			else
				terminated = true;	// a single quote is the closing delimiter.
		}
		else
			current_string_value += next_char;	// ordinary character, no case conversion for strings.
	}

	if (!terminated)
		error->flag(current_line_number, current_pos_on_line, 60);	// String not terminated before end of line.
	else if (current_string_value.empty())
		error->flag(current_line_number, current_pos_on_line, 125);	// Empty string literals are not in Lille.

	// A string token is returned even when unterminated (holding what was read so far) so that
	// one lexical mistake does not trigger a cascade of unrelated errors later on.
	current_symbol = new symbol(symbol::strng);
}


void scanner::scan_alpha()
{
	// Scan in a token beginning with a letter
	// This method takes care of reserved words and identifies in the language. These begin with a alphabetic character
	// and contain an unlimited number of significant characters. Note that lower case letters are converted to upper case
	// before being stored. For each identifier, a check is made to see if the identifier maps onto a reserved word.
	// Make sure that there are no trailing underscores

	bool malformed_ident {false};
	current_identifier_name = "";

	current_identifier_name += char(toupper(next_char)); 	// in case it is an identifier, we need to record what the identifier actually is.
	get_char();
	while (isalpha(next_char) or isdigit(next_char) or (next_char == '_'))
	{
		if ((next_char == '_') and (following_char() == '_'))
			malformed_ident = true;
		current_identifier_name += char(toupper(next_char));
		get_char();
	}
	if (malformed_ident or (current_identifier_name.at(current_identifier_name.length() - 1)) == '_')
		error->flag(current_line_number, current_pos_on_line, 61); 		// Illegal underscore in identifier.
	// check to see if the string matches an a reserved word
	if (current_identifier_name == "AND")
		current_symbol = new symbol(symbol::and_sym);
	else if (current_identifier_name == "BEGIN")
		current_symbol = new symbol(symbol::begin_sym);
	else if (current_identifier_name == "BOOLEAN")
		current_symbol = new symbol(symbol::boolean_sym);
	else if (current_identifier_name == "CONSTANT")
		current_symbol = new symbol(symbol::constant_sym);
	else if (current_identifier_name == "ELSE")
		current_symbol = new symbol(symbol::else_sym);
	else if (current_identifier_name == "ELSIF")
		current_symbol = new symbol(symbol::elsif_sym);
	else if (current_identifier_name == "END")
		current_symbol = new symbol(symbol::end_sym);
	else if (current_identifier_name == "EOF")
		current_symbol = new symbol(symbol::eof_sym);
	else if (current_identifier_name == "EXIT")
		current_symbol = new symbol(symbol::exit_sym);
	else if (current_identifier_name == "FALSE")
		current_symbol = new symbol(symbol::false_sym);
	else if (current_identifier_name == "FOR")
		current_symbol = new symbol(symbol::for_sym);
	else if (current_identifier_name == "FUNCTION")
		current_symbol = new symbol(symbol::function_sym);
	else if (current_identifier_name == "IF")
		current_symbol = new symbol(symbol::if_sym);
	else if (current_identifier_name == "IN")
		current_symbol = new symbol(symbol::in_sym);
	else if (current_identifier_name == "INTEGER")
		current_symbol = new symbol(symbol::integer_sym);
	else if (current_identifier_name == "IS")
		current_symbol = new symbol(symbol::is_sym);
	else if (current_identifier_name == "LOOP")
		current_symbol = new symbol(symbol::loop_sym);
	else if (current_identifier_name == "NOT")
		current_symbol = new symbol(symbol::not_sym);
	else if (current_identifier_name == "NULL")
		current_symbol = new symbol(symbol::null_sym);
	else if (current_identifier_name == "ODD")
		current_symbol = new symbol(symbol::odd_sym);
	else if (current_identifier_name == "OR")
		current_symbol = new symbol(symbol::or_sym);
	else if (current_identifier_name == "PRAGMA")
		current_symbol = new symbol(symbol::pragma_sym);
	else if (current_identifier_name == "PROCEDURE")
		current_symbol = new symbol(symbol::procedure_sym);
	else if (current_identifier_name == "PROGRAM")
		current_symbol = new symbol(symbol::program_sym);
	else if (current_identifier_name == "READ")
		current_symbol = new symbol(symbol::read_sym);
	else if (current_identifier_name == "REAL")
		current_symbol = new symbol(symbol::real_sym);
	else if (current_identifier_name == "REF")
		current_symbol = new symbol(symbol::ref_sym);
	else if (current_identifier_name == "RETURN")
		current_symbol = new symbol(symbol::return_sym);
	else if (current_identifier_name == "REVERSE")
		current_symbol = new symbol(symbol::reverse_sym);
	else if (current_identifier_name == "STRING")
		current_symbol = new symbol(symbol::string_sym);
	else if (current_identifier_name == "THEN")
		current_symbol = new symbol(symbol::then_sym);
	else if (current_identifier_name == "TRUE")
		current_symbol = new symbol(symbol::true_sym);
	else if (current_identifier_name == "VALUE")
		current_symbol = new symbol(symbol::value_sym);
	else if (current_identifier_name == "WHEN")
		current_symbol = new symbol(symbol::when_sym);
	else if (current_identifier_name == "WRITE")
		current_symbol = new symbol(symbol::write_sym);
	else if (current_identifier_name == "WRITELN")
		current_symbol = new symbol(symbol::writeln_sym);
	else if (current_identifier_name == "WHILE")
		current_symbol = new symbol(symbol::while_sym);
	else
		current_symbol = new symbol(symbol::identifier);
}


void scanner::scan_digit()
{
	// scan in a token beginning with a digit
	// Note that a unary operator such as -1 would be detected as a minus sign followed by a digit.

	// Lille number syntax:   digit_seq [ . digit_seq ] [ (E|e) (+|-) digit_seq ]
	//   - a number containing a period is REAL, otherwise it is INTEGER.
	//   - an INTEGER may only have a non-negative exponent (e.g. 1234E2 is the integer 123400).
	//
	// On entry next_char is the first digit.  Unlike scan_string(), nothing calls get_char() after
	// this function, so on exit next_char must be the first character AFTER the number.

	string int_digits = "";		// digits before the period (or the whole number if integer).
	string frac_digits = "";		// digits after the period.
	string exp_digits = "";			// digits of the exponent.
	char exp_sign = '+';			// sign of the exponent.
	bool is_real = false;			// true if the number contains a period.
	bool has_exp = false;			// true if the number has an exponent part.
	bool bad = false;				// true once an error has been reported for this number.

	// Only the first problem in a number is reported, so one malformed number gives one error message.
	auto report = [&](int err_no)
	{
		if (!bad)
			error->flag(current_line_number, current_pos_on_line, err_no);
		bad = true;
	};
	// Test for '0'..'9' without relying on the locale or on the sign of char.
	auto is_dig = [](char c) { return (c >= '0') and (c <= '9'); };

	// ---- Integer part -------------------------------------------------------------------------
	while (is_dig(next_char))
	{
		int_digits += next_char;
		get_char();
	}

	// ---- Fractional part ----------------------------------------------------------------------
	// A '.' only belongs to the number if it is NOT the first half of the range symbol "..".
	// This is why lookahead is needed:  in  1..10  the 1 is an integer and ".." is a range token.
	if ((next_char == '.') and (following_char() != '.'))
	{
		is_real = true;
		get_char();					// consume the period.
		if (is_dig(next_char))
		{
			while (is_dig(next_char))
			{
				frac_digits += next_char;
				get_char();
			}
		}
		else
			report(63);				// period must be followed by at least one digit.
	}

	// ---- Exponent part ------------------------------------------------------------------------
	if ((next_char == 'E') or (next_char == 'e'))
	{
		has_exp = true;
		get_char();					// consume the E.
		bool has_exp_sign = (next_char == '+') or (next_char == '-');
		if (has_exp_sign)
		{
			exp_sign = next_char;
			get_char();
		}
		while (is_dig(next_char))
		{
			exp_digits += next_char;
			get_char();
		}

		if (exp_digits.empty())
			report(64);				// E must be followed by digits.
		else if (!has_exp_sign)
			report(127);			// digits are present, but Lille requires an explicit + or - sign.
		// Lille puts no limit on how many digits an exponent has (0E+0001234 is valid).
		// Whether the number is representable is decided below from its value, so a
		// long exponent is only an error when the resulting value is too large.

		if ((!is_real) and (exp_sign == '-'))
			report(67);				// an integer may only have a non-negative exponent.
	}

	// A second decimal point after a number is part of one malformed numeric
	// literal. Consume its numeric tail so it cannot become a misleading range
	// token (for example, 12.34.56 or 1e+02.3).
	if ((next_char == '.') and is_dig(following_char()))
	{
		report(66);
		get_char();
		while (is_dig(next_char)) get_char();
	}

	// ---- Convert the characters to a value ----------------------------------------------------
	current_integer_value = 0;
	current_real_value = 0.0;

	if (is_real)
	{
		if (!bad)
		{
			// Rebuild a clean lexeme and let strtod do the conversion. strtod accepts an
			// exponent of any length: a value too large becomes infinity (error 66) and a
			// value too small to represent rounds to zero, which is a valid real.
			string lexeme = int_digits + "." + frac_digits;
			if (has_exp)
				lexeme += string("E") + exp_sign + exp_digits;
			double d = strtod(lexeme.c_str(), NULL);
			if (std::isinf(d) or (d > (double)FLT_MAX))
				report(66);			// does not fit in a float.
			else
				current_real_value = (float)d;
		}
		current_symbol = new symbol(symbol::real_num);
	}
	else
	{
		if (!bad)
		{
			// Build the value digit by digit, checking for overflow before it can happen.
			long long value = 0;
			bool overflow = false;
			for (size_t i = 0; (i < int_digits.length()) and (!overflow); i++)
			{
				value = (value * 10) + (int_digits[i] - '0');
				if (value > INT_MAX)
					overflow = true;
			}
			// Apply a (non-negative) exponent: multiply by 10 that many times.
			// The exponent can have any number of digits, so it is read digit by digit
			// and capped: any non-zero integer times 10^10 already exceeds INT_MAX,
			// so a cap of 100 changes no result and cannot overflow 'times' itself.
			if (has_exp and (!overflow) and (value != 0))
			{
				int times = 0;
				for (char c : exp_digits)
					times = std::min(times * 10 + (c - '0'), 100);
				for (int i = 0; (i < times) and (!overflow); i++)
				{
					value *= 10;
					if (value > INT_MAX)
						overflow = true;
				}
			}
			if (overflow)
				report(68);				// integer too large to represent.
			else
				current_integer_value = (int)value;
		}
		current_symbol = new symbol(symbol::integer);
	}

	// Even a malformed number is returned as a number token (value 0) so that the parser
	// does not report extra, unrelated errors because of one bad literal.
}


void scanner::scan_special_symbol()
{
// scan in a token beginning with a special character
	switch (next_char)		// handle multiple character tokens first, the single character tokens
	{
	case ':':	// BECOMES or a COLON
		if (following_char() == '=')
		{
			current_symbol = new symbol(symbol::becomes_sym);
			get_char();
		}
		else
			current_symbol = new symbol(symbol::colon_sym);
		break;
	case '<':	// LESS THAN, LESS OR EQUAL, or NOT EQUAL
		if (following_char() == '=')
		{
			current_symbol = new symbol(symbol::less_or_equal_sym);
			get_char();
		}
		else if (following_char() == '>')
		{
			current_symbol = new symbol(symbol::not_equals_sym);
			get_char();
		}
		else
			current_symbol = new symbol(symbol::less_than_sym);
		break;
	case '>':	// GREATER THAN, or GREATER OR EQUAL
		if (following_char() == '=')
		{
			current_symbol = new symbol(symbol::greater_or_equal_sym);
			get_char();
		}
		else
			current_symbol = new symbol(symbol::greater_than_sym);
		break;
	case '*':	// ASTERISK or POWER symbol
		if (following_char() == '*')
		{
			current_symbol = new symbol(symbol::power_sym);
			get_char();
		}
		else
			current_symbol = new symbol(symbol::asterisk_sym);
		break;
	case '.':	// RANGE symbol
		if (following_char() == '.')
		{
			current_symbol = new symbol(symbol::range_sym);
			get_char();
		}
		else if (following_char() >= '0' && following_char() <= '9')
		{
			// Keep the malformed decimal together and supply the same real
			// placeholder used for other malformed real literals.
			error->flag(current_line_number, current_pos_on_line, 66);
			get_char();
			while (following_char() >= '0' && following_char() <= '9') get_char();
			current_real_value = 0.0;
			current_symbol = new symbol(symbol::real_num);
		}
		else
		{
			current_symbol = new symbol(symbol::nul);
			error->flag(current_line_number, current_pos_on_line, 22);	// Expected a range token.
		}
		break;
	case '"':	// Start of a string
		scan_string();
		break;
	case '&':
		current_symbol = new symbol(symbol::ampersand_sym);
		break;
	case '/':
		current_symbol = new symbol(symbol::slash_sym);
		break;
	case ';':
		current_symbol = new symbol(symbol::semicolon_sym);
		break;
	case '(':
		current_symbol = new symbol(symbol::left_paren_sym);
		break;
	case ')':
		current_symbol = new symbol(symbol::right_paren_sym);
		break;
	case ',':
		current_symbol = new symbol(symbol::comma_sym);
		break;
	case '+':
		current_symbol = new symbol(symbol::plus_sym);
		break;
	case '-':
		current_symbol = new symbol(symbol::minus_sym);
		break;
	case '=':
		current_symbol = new symbol(symbol::equals_sym);
		break;
	default:
		current_symbol = new symbol(symbol::nul);
		error->flag(current_line_number, current_pos_on_line, 74); 	// illegal character.
		break;
	}
	get_char();	// get the next character

}


void scanner::parse_pragma()
{
	// Shlok Jain, CSC-4510 (Completed Compiler): pragma semantics.
	//   <pragma> ::= pragma <pragma_name> ( <digit_seq> | <ident> ) ;
	//   error_limit(n)  report at most n errors, then abort compilation
	//   trace(v)        mark variable v as traced (v must be declared and in scope)
	//   untrace(v)      clear that mark (same rule for v)
	//   debug(on|off)   trace all variables on / off
	// Pragmas are handled here, in the scanner; the parser never sees them.
	// A malformed pragma reports ONE error and skips to its ';', so a single
	// mistake cannot produce a chain of follow-on errors.
	//
	// On entry the PRAGMA keyword has been read. Each get_token() call below
	// reads the next token into current_token; the get_token() that consumes
	// the final ';' leaves the token AFTER the pragma for the parser.

	auto sym_now = [&]() { return current_token->get_sym(); };
	auto skip_rest = [&](int err_no)
	{
		error->flag(current_token->get_line_number(), current_token->get_pos_on_line(), err_no);
		while ((sym_now() != symbol::semicolon_sym) and (sym_now() != symbol::end_of_program))
			get_token();
		if (sym_now() == symbol::semicolon_sym)
			get_token();		// consume the ';' that ends the bad pragma
	};

	get_token();				// the pragma name
	if (sym_now() != symbol::identifier)
		return skip_rest(69);					// Malformed pragma.
	const string pragma_name = current_token->get_identifier_value();
	if ((pragma_name != "ERROR_LIMIT") and (pragma_name != "TRACE")
			and (pragma_name != "UNTRACE") and (pragma_name != "DEBUG"))
		return skip_rest(70);					// Illegal pragma name.

	get_token();				// every pragma takes one argument in parentheses
	if (sym_now() != symbol::left_paren_sym)
		return skip_rest(20);					// A left parenthesis is expected.

	get_token();				// the argument
	token* argument = current_token;
	if ((pragma_name == "ERROR_LIMIT") and (sym_now() != symbol::integer))
		return skip_rest(71);					// ERROR_LIMIT requires a numeric argument.
	if (((pragma_name == "TRACE") or (pragma_name == "UNTRACE")) and (sym_now() != symbol::identifier))
		return skip_rest(72);					// TRACE / UNTRACE require a variable name.
	if ((pragma_name == "DEBUG") and ((sym_now() != symbol::identifier)
			or ((argument->get_identifier_value() != "ON") and (argument->get_identifier_value() != "OFF"))))
		return skip_rest(73);					// DEBUG requires ON or OFF.

	get_token();
	if (sym_now() != symbol::right_paren_sym)
		return skip_rest(21);					// A right parenthesis is expected.

	// The pragma is well formed: apply it.
	if (pragma_name == "ERROR_LIMIT")
		error->set_error_limit(argument->get_integer_value());
	else if ((pragma_name == "TRACE") or (pragma_name == "UNTRACE"))
	{
		// v must already be declared and in scope (lille handout, pragmas).
		int result = id_tab->set_trace(argument->get_identifier_value(), pragma_name == "TRACE");
		if (result != 0)
			error->flag(argument->get_line_number(), argument->get_pos_on_line(), result);
	}
	else	// DEBUG
		id_tab->set_trace_all(argument->get_identifier_value() == "ON");

	get_token();
	if (sym_now() == symbol::semicolon_sym)
		get_token();			// consume ';'  -> current_token is the token after the pragma
	else
		error->flag(current_token->get_line_number(), current_token->get_pos_on_line(), 5);	// ';' expected
}



bool scanner::have(symbol::symbol_type s)
// Returns true if the current token is an s symbol, false otherwise.
{
	if (current_token->get_sym() == s)
		return true;
	else
		return false;
}


void scanner::must_be(symbol::symbol_type s)
// The current token must be an s symbol otherwise it is a syntax error. If the current token matches
// the symbol s, then the scanner discards the token and advances to the next token in the source file.
{
	if (current_token->get_sym() == s)
		get_token();
	else
		error->flag(current_token, error_message(s));
}


token* scanner::this_token()
// Returns the current token, without advancing to the next token in the input stream.
{
	token* result = new token();
	result = current_token;
	return result;
}
