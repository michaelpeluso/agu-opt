cmake_minimum_required(VERSION 3.20)
project(cpp_port C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include_directories(${CMAKE_SOURCE_DIR})

# ---------------------------------------------------------------------------
# LLVM 17 is required for all targets.
# ---------------------------------------------------------------------------
find_package(LLVM 17 REQUIRED CONFIG
    PATHS /usr/lib/llvm-17/lib/cmake/llvm
    NO_DEFAULT_PATH)

message(STATUS "LLVM ${LLVM_PACKAGE_VERSION} found at ${LLVM_DIR}")

separate_arguments(LLVM_DEFINITIONS_LIST NATIVE_COMMAND "${LLVM_DEFINITIONS}")

# ---------------------------------------------------------------------------
# algorithms — pure C++17 algorithm implementations.
# No LLVM headers; fully portable and independently testable.
#
#   su::su_label / su::flip_commutative  (Sethi-Ullman 1970)
#   irc::briggs_test / irc::george_test / irc::coalesce_pairs  (George & Appel 1996)
#   cb::IGNode / cb::simplify_and_push   (Chaitin-Briggs 1994 — machine-independent parts)
# ---------------------------------------------------------------------------
add_library(algorithms STATIC
    opt/algorithms/sethi_ullman.cpp
    opt/algorithms/irc_coalesce.cpp
    opt/algorithms/cb_coloring.cpp
    opt/algorithms/mwpc.cpp
)
target_include_directories(algorithms PUBLIC ${CMAKE_SOURCE_DIR})
target_compile_options(algorithms PRIVATE -fPIC)

# ---------------------------------------------------------------------------
# NPMPassesPlugin — LLVM New Pass Manager IR-level plugin.
#
# Registers two function passes:
#   alg-opt       Sethi-Ullman operand reordering
#   stack-layout  MWPC-based alloca reordering
#
# Usage:
#   opt-17 --load-pass-plugin=./libNPMPassesPlugin.so \
#          --passes="mem2reg,alg-opt,stack-layout" input.ll -S -o output.ll
# ---------------------------------------------------------------------------
add_library(NPMPassesPlugin MODULE
    opt/plugins/npm_plugin_entry.cpp
    opt/plugins/su_pass.cpp
    opt/plugins/stack_layout_pass.cpp
)
target_include_directories(NPMPassesPlugin PRIVATE ${LLVM_INCLUDE_DIRS})
target_compile_definitions(NPMPassesPlugin PRIVATE ${LLVM_DEFINITIONS_LIST})
target_compile_options(NPMPassesPlugin PRIVATE -fno-rtti -fno-exceptions)
target_link_libraries(NPMPassesPlugin PRIVATE algorithms)
# All LLVM symbols are provided by the host opt/clang process at runtime.
target_link_options(NPMPassesPlugin PRIVATE -Wl,--allow-shlib-undefined)
add_custom_command(TARGET NPMPassesPlugin POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:NPMPassesPlugin>
        ${CMAKE_SOURCE_DIR}/libNPMPassesPlugin.so
    COMMENT "Installing NPMPassesPlugin → ${CMAKE_SOURCE_DIR}/libNPMPassesPlugin.so"
)

# ---------------------------------------------------------------------------
# CBRegAllocPlugin — LLVM machine-level RegisterRegAlloc plugin.
#
# Implements Chaitin-Briggs optimistic-coloring register allocation.
# The interference graph node type and simplify-and-push phase are shared
# with the algorithms library; the LLVM adapter (buildIG, tryColor) lives here.
#
# Usage:
#   clang-17 -O1 \
#     -Xclang -load -Xclang ./libCBRegAllocPlugin.so \
#     -mllvm -regalloc=cb  input.ll -o output
# ---------------------------------------------------------------------------
add_library(CBRegAllocPlugin MODULE
    opt/plugins/cb_regalloc_plugin.cpp
    opt/plugins/cb_irc_phase.cpp
    opt/plugins/cb_mwpc_phase.cpp
)
target_include_directories(CBRegAllocPlugin PRIVATE ${LLVM_INCLUDE_DIRS})
target_compile_definitions(CBRegAllocPlugin PRIVATE ${LLVM_DEFINITIONS_LIST})
target_compile_options(CBRegAllocPlugin PRIVATE -fno-rtti -fno-exceptions)
target_link_libraries(CBRegAllocPlugin PRIVATE algorithms)
target_link_options(CBRegAllocPlugin PRIVATE -Wl,--allow-shlib-undefined)
add_custom_command(TARGET CBRegAllocPlugin POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:CBRegAllocPlugin>
        ${CMAKE_SOURCE_DIR}/libCBRegAllocPlugin.so
    COMMENT "Installing CBRegAllocPlugin → ${CMAKE_SOURCE_DIR}/libCBRegAllocPlugin.so"
)
