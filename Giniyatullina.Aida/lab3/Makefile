CXX ?= c++
CXXFLAGS ?= -std=c++17 -O2 -g -Wall -Wextra -Werror -pthread -D_GNU_SOURCE
CPPFLAGS += -Isrc

SOURCES := $(wildcard src/*.cpp)
LIB_SOURCES := $(filter-out src/main.cpp,$(SOURCES))
HEADERS := $(wildcard src/*.hpp)

.PHONY: all test clean

all: lab3

lab3: src/main.cpp $(LIB_SOURCES) $(HEADERS)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) src/main.cpp $(LIB_SOURCES) -o $@

structure_tests: tests/structure_tests.cpp $(LIB_SOURCES) $(HEADERS)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/structure_tests.cpp $(LIB_SOURCES) -o $@

queue_stress: tests/queue_stress.cpp $(LIB_SOURCES) $(HEADERS)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/queue_stress.cpp $(LIB_SOURCES) -o $@

test: lab3 structure_tests queue_stress
	bash tests/run_tests.sh

clean:
	$(RM) lab3 structure_tests queue_stress