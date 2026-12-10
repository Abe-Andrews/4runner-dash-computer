# Builds the portable UI core as a shared library for the desktop simulator.
CXX      ?= clang++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -fPIC
SRC      := $(wildcard core/*.cpp)
HDR      := $(wildcard core/*.h)
LIB      := build/libovercore$(if $(filter Darwin,$(shell uname)),.dylib,.so)

.PHONY: all sim shots clean

all: $(LIB)

$(LIB): $(SRC) $(HDR)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -shared $(SRC) -o $@

sim: $(LIB)
	python3 sim/sim.py

shots: $(LIB)
	python3 sim/sim.py --shots build/shots

clean:
	rm -rf build
