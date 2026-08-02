cmake_minimum_required(VERSION 3.20)
project(agu_opt C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---------------------------------------------------------------------------
# No LLVM dependency. clang is invoked as an external front end by the Python
# harness to emit .ll text, which src/ir/ parses itself. This tree builds with
# any C++17 compiler on any platform.
# ---------------------------------------------------------------------------

include_directories(${CMAKE_SOURCE_DIR}/src)

# ---------------------------------------------------------------------------
# algorithms — the classical algorithms. Pure C++17, no I/O, no IR
# dependency; each is independently unit-testable.
#
#   su::su_label / su::flip_commutative        Sethi & Ullman 1970
#   cb::simplify_and_push / select_and_assign  Briggs, Cooper & Torczon 1994
#   irc::briggs_test / george_test             George & Appel 1996
#   mwpc::build_access_graph / solve           Liao 1995 (greedy path cover)
# ---------------------------------------------------------------------------
add_library(algorithms STATIC
    src/algorithms/sethi_ullman.cpp
    src/algorithms/irc_coalesce.cpp
    src/algorithms/cb_coloring.cpp
    src/algorithms/mwpc.cpp
)
target_include_directories(algorithms PUBLIC ${CMAKE_SOURCE_DIR}/src)

# ---------------------------------------------------------------------------
# Targets below are declared but not yet populated — see docs/PLAN.md §6.
# Each add_library() stays commented out until its first source file exists so
# the tree always configures cleanly.
# ---------------------------------------------------------------------------

# ir      — .ll text -> linear 3-address IR, CFG, liveness
# add_library(ir STATIC src/ir/parse_ll.cpp src/ir/cfg.cpp src/ir/liveness.cpp)
# target_link_libraries(ir PUBLIC algorithms)

# model   — parameterized unit-increment AGU machine model + cost evaluator
# add_library(model STATIC src/model/machine.cpp src/model/agu_cost.cpp)

# pipeline — stage driver wiring algorithms + ir + model together
# add_library(pipeline STATIC src/pipeline/driver.cpp)
# target_link_libraries(pipeline PUBLIC algorithms ir model)

# tools/agu-opt — CLI entry point
# add_executable(agu-opt tools/agu_opt_main.cpp)
# target_link_libraries(agu-opt PRIVATE pipeline)

# ---------------------------------------------------------------------------
# Tests — hand-checked cases from the source papers (docs/PLAN.md §7 Phase 2).
# ---------------------------------------------------------------------------
enable_testing()
# add_executable(unit_tests tests/test_main.cpp)
# target_link_libraries(unit_tests PRIVATE algorithms model)
# add_test(NAME unit_tests COMMAND unit_tests)
