# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Builds and runs the 68000 test harness, against the SingleStepTests
#                   680x0 tests (downloaded at a fixed version).
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       make                all the tests
#       make test ONLY=ADD  only the files whose names start ADD (e.g. ADD.b, ADDA.l, ADDX.w)
#       make test ARGS=-v   show the first failures of each file (-a : address errors too)
#       make disassembly    check the disassembler against the tests' names and lengths
#
#       The tests are about 200MB, downloaded once into build/, and made into text there
#       (convert.py) the first time.
#
# *******************************************************************************************
# *******************************************************************************************

TESTS_VERSION = e0d5ece9670205cc84a0101081837deb446f86a3
BUILD = build
TESTS = $(BUILD)/680x0-$(TESTS_VERSION)
CONVERTED = $(BUILD)/tests
LIB = ../..
ONLY =
ARGS =

CFLAGS = -O2 -Wall -Wno-unused-variable -Wno-unused-but-set-variable -DRUNTIME \
         -I../include -I$(LIB)/common/include

all: test

$(TESTS)/.download-complete:
	mkdir -p $(BUILD)
	rm -rf $(TESTS).download
	git init -q $(TESTS).download
	git -C $(TESTS).download remote add origin https://github.com/SingleStepTests/680x0.git
	git -C $(TESTS).download fetch -q --depth 1 origin $(TESTS_VERSION)
	git -C $(TESTS).download -c advice.detachedHead=false checkout -q FETCH_HEAD
	touch $(TESTS).download/.download-complete
	rm -rf $(TESTS)
	mv $(TESTS).download $(TESTS)

$(CONVERTED)/map.txt: $(TESTS)/.download-complete convert.py
	python3 convert.py $(TESTS)/68000/v1 $(TESTS)/map/68000.official.json $(CONVERTED)

SOURCES = harness.c ../src/cpu_state.c ../src/cpu_decode.c ../src/cpu_patterns.c ../src/cpu_disassemble.c

$(BUILD)/harness: $(SOURCES) $(wildcard ../include/*.h)
	mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ $(SOURCES)

test: $(BUILD)/harness $(CONVERTED)/map.txt
	$(BUILD)/harness $(ARGS) $(CONVERTED)/map.txt $(filter-out %/map.txt,$(sort $(wildcard $(CONVERTED)/$(ONLY)*.txt))) 

disassembly: $(BUILD)/harness $(CONVERTED)/map.txt
	$(BUILD)/harness -s $(CONVERTED)/map.txt $(filter-out %/map.txt,$(sort $(wildcard $(CONVERTED)/$(ONLY)*.txt))) >/dev/null
	python3 checkdisassembly.py $(BUILD)/disassembly.txt

clean:
	rm -f $(BUILD)/harness
