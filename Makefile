CXX ?= c++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror
PYTHON ?= python3

.PHONY: all test clean

all: build/campus-dispatch

build:
	mkdir -p $@

build/campus-dispatch: src/main.cpp $(wildcard src/*.hpp) | build
	$(CXX) $(CXXFLAGS) $< -o $@

build/algorithms: tests/algorithms.cpp $(wildcard src/*.hpp) | build
	$(CXX) $(CXXFLAGS) $< -o $@

test: build/campus-dispatch build/algorithms
	./build/algorithms
	$(PYTHON) tests/test_cli.py ./build/campus-dispatch

clean:
	rm -rf build
