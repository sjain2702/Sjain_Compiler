# makefile - builds the Lille compiler (scanner + parser + semantic analysis +
#            symbol table + PAL code generation) and the PAL machine.
# Student : Shlok Jain
# Course  : CSC-4510
# Code Generation phase: added code_gen.o, and the "pal" target, which builds
# the provided PAL machine interpreter from ../PAL so generated code can be run.
# Each object file lists the .cpp file and EVERY project header it includes,
# directly or through another header, so changing a header rebuilds exactly
# the object files that use it (checked with g++ -MM).
#
#   make         build ./compiler and ./pal
#   make test    rebuild and run the regression suite (tests/run_tests.sh),
#                including the code generation tests (tests/codegen)
#   make clean   remove object files and the executables
#
# Typical use:
#   ./compiler tests/codegen/cg01_expressions.lille    writes tests/codegen/cg01_expressions.pal
#   ./pal tests/codegen/cg01_expressions.pal           runs it on the PAL machine

CXX = g++
CXXFLAGS = -std=c++20
OBJS = compiler.o parser.o code_gen.o scanner.o id_table.o error_handler.o token.o symbol.o lille_type.o lille_kind.o lille_exception.o

# The first target is the default: "make" builds both programs.
all: compiler pal

# Link: combine the object files into the compiler.
compiler: $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o compiler
	echo Compilation complete.

# Compile: one object file per source file.
compiler.o: compiler.cpp parser.h scanner.h symbol.h token.h error_handler.h id_table.h lille_type.h lille_kind.h lille_exception.h code_gen.h
	$(CXX) $(CXXFLAGS) -c compiler.cpp

parser.o: parser.cpp parser.h scanner.h symbol.h token.h error_handler.h id_table.h lille_type.h lille_kind.h lille_exception.h code_gen.h
	$(CXX) $(CXXFLAGS) -c parser.cpp

code_gen.o: code_gen.cpp code_gen.h
	$(CXX) $(CXXFLAGS) -c code_gen.cpp

scanner.o: scanner.cpp scanner.h symbol.h token.h error_handler.h id_table.h lille_type.h lille_kind.h lille_exception.h
	$(CXX) $(CXXFLAGS) -c scanner.cpp

id_table.o: id_table.cpp id_table.h token.h symbol.h error_handler.h lille_type.h lille_kind.h lille_exception.h code_gen.h
	$(CXX) $(CXXFLAGS) -c id_table.cpp

error_handler.o: error_handler.cpp error_handler.h token.h symbol.h lille_exception.h
	$(CXX) $(CXXFLAGS) -c error_handler.cpp

token.o: token.cpp token.h symbol.h lille_exception.h
	$(CXX) $(CXXFLAGS) -c token.cpp

symbol.o: symbol.cpp symbol.h
	$(CXX) $(CXXFLAGS) -c symbol.cpp

lille_type.o: lille_type.cpp lille_type.h lille_exception.h
	$(CXX) $(CXXFLAGS) -c lille_type.cpp

lille_kind.o: lille_kind.cpp lille_kind.h
	$(CXX) $(CXXFLAGS) -c lille_kind.cpp

lille_exception.o: lille_exception.cpp lille_exception.h
	$(CXX) $(CXXFLAGS) -c lille_exception.cpp

# The provided PAL machine (unchanged), built from the PAL folder next to this one.
pal: ../PAL/pal.cpp ../PAL/Memory_cell.cpp ../PAL/Memory_cell.h
	$(CXX) $(CXXFLAGS) ../PAL/pal.cpp ../PAL/Memory_cell.cpp -o pal
	echo PAL machine built.

test: all
	sh tests/run_tests.sh

clean:
	rm -f *.o compiler pal
	echo Clean complete.

.PHONY: all test clean
