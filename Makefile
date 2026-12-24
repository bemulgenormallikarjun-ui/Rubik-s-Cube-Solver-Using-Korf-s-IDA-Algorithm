CXX      := g++
CXXFLAGS := -std=c++14 -O3 -Wall -Wextra -Ibackend/include
BUILD    := build

CORE_SRCS := \
	backend/src/Cube.cpp \
	backend/src/CubieCube.cpp \
	backend/src/MoveGenerator.cpp \
	backend/src/PatternDatabase.cpp \
	backend/src/Heuristic.cpp \
	backend/src/Solver.cpp \
	backend/src/BFS.cpp \
	backend/src/DFS.cpp \
	backend/src/IDDFS.cpp \
	backend/src/IDAStar.cpp

CORE_OBJS := $(patsubst backend/src/%.cpp,$(BUILD)/%.o,$(CORE_SRCS))

ifeq ($(OS),Windows_NT)
	EXE := .exe
	MKDIR = if not exist "$(BUILD)" mkdir "$(BUILD)"
	RM = if exist "$(BUILD)" rmdir /s /q "$(BUILD)"
else
	EXE :=
	MKDIR = mkdir -p $(BUILD)
	RM = rm -rf $(BUILD)
endif

SOLVER_BIN := $(BUILD)/rubiks_solver$(EXE)
TEST_BIN   := $(BUILD)/rubiks_tests$(EXE)

.PHONY: all test pdb clean run

all: $(SOLVER_BIN) $(TEST_BIN)

$(BUILD):
	$(MKDIR)

$(BUILD)/%.o: backend/src/%.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(SOLVER_BIN): $(CORE_OBJS) $(BUILD)/main.o
	$(CXX) $(CXXFLAGS) $^ -o $@

$(TEST_BIN): $(CORE_OBJS) $(BUILD)/test_runner.o
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD)/test_runner.o: backend/tests/test_runner.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

test: $(TEST_BIN)
	./$(TEST_BIN)

pdb: $(SOLVER_BIN)
	./$(SOLVER_BIN) --build-pdb --data-dir backend/data

run: $(SOLVER_BIN)
	node server.js

clean:
	$(RM)
