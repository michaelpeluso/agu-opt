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
#   mwpc::build_access_graph / solve           Liao 1996 (greedy path cover)
# ---------------------------------------------------------------------------
add_library(algorithms STATIC
    src/algorithms/sethi_ullman.cpp
    src/algorithms/irc_coalesce.cpp
    src/algorithms/cb_coloring.cpp
    src/algorithms/mwpc.cpp
)
target_include_directories(algorithms PUBLIC ${CMAKE_SOURCE_DIR}/src)

# ---------------------------------------------------------------------------
# model — parameterized AGU machine model M(G,A,R) + cost evaluator.
#
#   agu::soa_cost / goa_cost              cost under M(G,A,R)  (PLAN.md §1.4, §2)
#   agu::brute_force_optimal_soa          exact n!/2 oracle    (PLAN.md §6 Phase 1)
#
# Depends on algorithms/ for the access-graph type and builder. The reverse is
# forbidden: algorithms/ stays free of ir/ and model/ (PLAN.md §5).
# ---------------------------------------------------------------------------
add_library(model STATIC
    src/model/agu_cost.cpp
)
target_link_libraries(model PUBLIC algorithms)
target_include_directories(model PUBLIC ${CMAKE_SOURCE_DIR}/src)

# ---------------------------------------------------------------------------
# ir — readers for CS 6291 three-address code and clang -O0 LLVM IR, plus the
# front-end stages ported from the author's hw3 Python.
#
#   ir::basic_blocks / control_flow_graph        leader rules, CFG
#   ir::liveness / webs / interference_graph     dataflow, webs, interference
# ---------------------------------------------------------------------------
add_library(ir STATIC
    src/ir/read_three_address.cpp
    src/ir/read_ll.cpp
    src/ir/blocks.cpp
    src/ir/liveness.cpp
)
target_include_directories(ir PUBLIC ${CMAKE_SOURCE_DIR}/src)

# pipeline — runs every stage in order (docs/PLAN.md §3)
add_library(pipeline STATIC src/pipeline/driver.cpp)
target_link_libraries(pipeline PUBLIC ir algorithms model)

# tools/agu-opt — command-line entry point
add_executable(agu-opt tools/agu_opt_main.cpp)
target_link_libraries(agu-opt PRIVATE pipeline)

# ---------------------------------------------------------------------------
# Tests — hand-checked cases from the source papers (docs/PLAN.md §6 Phase 2).
# ---------------------------------------------------------------------------
enable_testing()
add_executable(unit_tests
    tests/test_main.cpp
    tests/test_agu_cost.cpp
    tests/test_mwpc.cpp
    tests/test_sethi_ullman.cpp
    tests/test_irc_coalesce.cpp
    tests/test_cb_coloring.cpp
    tests/test_ir.cpp
    tests/test_pipeline.cpp
)
target_link_libraries(unit_tests PRIVATE pipeline)
target_include_directories(unit_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)
add_test(NAME unit_tests COMMAND unit_tests)

# ---------------------------------------------------------------------------
# bench — algorithms vs exact answers on synthetic inputs, fixed seed. Not a
# ctest: a full run takes about three minutes.
# ---------------------------------------------------------------------------
add_executable(bench bench/bench.cpp)
target_link_libraries(bench PRIVATE algorithms model)
