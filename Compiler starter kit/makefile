# makefile - builds the Lille compiler (scanner + parser + semantic analysis +
#            symbol table + PAL code generation) and the PAL machine.
# Student : Shlok Jain
# Course  : CSC-4510
# Code Generation phase: added code_gen.o, and the "pal" target, which builds
# the provided PAL machine interpreter from ../PAL so generated code can be run.
#   make         build ./compiler and ./pal
#   make test    rebuild and run the regression suite (tests/run_tests.sh),
#                including the code generation tests (tests/codegen)
#   make clean   remove object files and the executables
#
# Typical use:
#   ./compiler tests/codegen/cg01_arithmetic.lille     writes tests/codegen/cg01_arithmetic.pal
#   ./pal tests/codegen/cg01_arithmetic.pal            runs it on the PAL machine

OBJECTS = compiler.o parser.o error_handler.o lille_exception.o scanner.o id_table.o symbol.o token.o lille_type.o lille_kind.o code_gen.o

all: compiler pal

compiler: $(OBJECTS)
	g++ -std=c++20 -o compiler $(OBJECTS)
	echo Compilation complete.

compiler.o: parser.h scanner.h error_handler.h id_table.h code_gen.h compiler.cpp
	g++ -std=c++20 -c compiler.cpp

parser.o: parser.h scanner.h token.h error_handler.h id_table.h lille_type.h lille_kind.h code_gen.h parser.cpp
	g++ -std=c++20 -c parser.cpp

code_gen.o: code_gen.h code_gen.cpp
	g++ -std=c++20 -c code_gen.cpp

error_handler.o: lille_exception.o token.o error_handler.h error_handler.cpp
	g++ -std=c++20 -c error_handler.cpp

id_table.o: id_table.h id_table.cpp lille_type.h lille_kind.h token.h error_handler.h code_gen.h
	g++ -std=c++20 -c id_table.cpp

lille_type.o: lille_type.h lille_type.cpp
	g++ -std=c++20 -c lille_type.cpp

lille_kind.o: lille_kind.h lille_kind.cpp
	g++ -std=c++20 -c lille_kind.cpp

lille_exception.o:	lille_exception.h lille_exception.cpp
	g++ -std=c++20 -c lille_exception.cpp

scanner.o: error_handler.o lille_exception.o token.o symbol.o id_table.o scanner.h scanner.cpp
	g++ -std=c++20 -c scanner.cpp

symbol.o: symbol.h symbol.cpp
	g++ -std=c++20 -c symbol.cpp

token.o: lille_exception.o symbol.o token.h token.cpp
	g++ -std=c++20 -c token.cpp

# The provided PAL machine (unchanged), built from the PAL folder next to this one.
pal: ../PAL/pal.cpp ../PAL/Memory_cell.cpp ../PAL/Memory_cell.h
	g++ -std=c++20 -o pal ../PAL/pal.cpp ../PAL/Memory_cell.cpp
	echo PAL machine built.

test: all
	sh tests/run_tests.sh

clean:
	rm -f *.o compiler pal
	echo Clean complete

.PHONY: all test clean
