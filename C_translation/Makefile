# Builds the C translation of nucleosome_prediction.pl.
#
#   make           build dist/nucleosome_prediction-c-<version>-<os>-<cpu>
#   make check     run the tests and compare with the saved checksums
#   make compare   run the tests with the original Perl version as well and compare
#                  the outputs byte for byte (needs the original, see README.md)
#   make clean     remove what make built

CXX ?= g++
CXXFLAGS ?= -O2
LDFLAGS ?=

# These come after CXXFLAGS so that they always apply. They keep the floating
# point results the same as map_learn_static's: no fused multiply-add, no fast-math
# reordering, and log() and exp() always come from the C library.
FPFLAGS = -ffp-contract=off -fno-fast-math -fno-builtin-log -fno-builtin-exp
STD = -std=c++17
WARN = -Wall -Wextra
# libstdc++ and libgcc are linked in, so the program only needs the C library.
# If the compiler has no static libstdc++ (libstdc++.a), the program uses the
# shared libraries (libstdc++.so.6 and libgcc_s.so.1) instead.
ifneq ($(findstring /,$(shell $(CXX) -print-file-name=libstdc++.a 2>/dev/null)),)
STATIC = -static-libstdc++ -static-libgcc
else
STATIC =
endif

# Where the original checkout is, for make compare.
ORIG_DIR ?= ..

# The program's name is like the one make standalone gives the packaged Perl version
# (../dist/nucleosome_prediction-perl-<version>-<os>-<cpu>), with "c" for the C
# translation. The version number comes from ../VERSION. To build outside the repo,
# give it with make VERSION=...
VERSION := $(shell cat ../VERSION 2>/dev/null | tr -cd 'A-Za-z0-9._-')
OS_TAG := $(shell sh os_tag.sh)
CPU := $(shell uname -m)
PROGRAM = dist/nucleosome_prediction-c-$(VERSION)-$(OS_TAG)-$(CPU)

SRC = $(wildcard src/*.cpp)
OBJ = $(patsubst src/%.cpp,build/%.o,$(SRC))
MODELS = models/nucleosome_model_1208.gxw models/uniform.gxw

all: $(PROGRAM)

$(PROGRAM): $(OBJ)
	@if [ -z "$(VERSION)" ]; then echo "Error: can't read the version number from ../VERSION. Give it with make VERSION=..." >&2; exit 1; fi
	@mkdir -p dist
	$(CXX) $(CXXFLAGS) $(FPFLAGS) $(LDFLAGS) $(STATIC) -o $@ $(OBJ)

build/%.o: src/%.cpp | build
	$(CXX) $(STD) $(WARN) $(CXXFLAGS) $(FPFLAGS) -Isrc -Ibuild -MMD -MP -c -o $@ $<

# The model files go into the program as two string constants.
build/model.o: build/models_data.h

build/models_data.h: $(MODELS) | build
	@if grep -q ')GXW"' $(MODELS); then echo "Error: a model file contains )GXW\"" >&2; exit 1; fi
	{ printf 'static const char kNucleosomeModelGxw[] = R"GXW('; cat models/nucleosome_model_1208.gxw; \
	  printf ')GXW";\n'; \
	  printf 'static const char kUniformGxw[] = R"GXW('; cat models/uniform.gxw; printf ')GXW";\n'; } > $@.tmp
	mv $@.tmp $@

build:
	mkdir -p build

check: $(PROGRAM)
	PROG="$(abspath $(PROGRAM))" tests/check.sh

compare: $(PROGRAM)
	PROG="$(abspath $(PROGRAM))" ORIG_DIR="$(ORIG_DIR)" tests/compare.sh

# Prints the path of the program, for the test scripts
print-program:
	@echo "$(abspath $(PROGRAM))"

clean:
	rm -rf build dist

.PHONY: all check compare print-program clean

-include $(OBJ:.o=.d)
