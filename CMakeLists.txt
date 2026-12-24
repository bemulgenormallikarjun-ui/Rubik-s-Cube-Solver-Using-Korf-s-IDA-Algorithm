cmake_minimum_required(VERSION 3.12)
project(RubiksCubeSolver VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CORE_SOURCES
    backend/src/Cube.cpp
    backend/src/CubieCube.cpp
    backend/src/MoveGenerator.cpp
    backend/src/PatternDatabase.cpp
    backend/src/Heuristic.cpp
    backend/src/Solver.cpp
    backend/src/BFS.cpp
    backend/src/DFS.cpp
    backend/src/IDDFS.cpp
    backend/src/IDAStar.cpp
)

add_library(rubiks_core STATIC ${CORE_SOURCES})
target_include_directories(rubiks_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/backend/include)

if(MSVC)
    target_compile_options(rubiks_core PRIVATE /O2 /W4)
else()
    target_compile_options(rubiks_core PRIVATE -O3 -Wall -Wextra)
endif()

add_executable(rubiks_solver backend/src/main.cpp)
target_link_libraries(rubiks_solver PRIVATE rubiks_core)

enable_testing()
add_executable(rubiks_tests backend/tests/test_runner.cpp)
target_link_libraries(rubiks_tests PRIVATE rubiks_core)
add_test(NAME RubiksUnitTests COMMAND rubiks_tests)
