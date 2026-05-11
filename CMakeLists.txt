cmake_minimum_required(VERSION 3.20)
project(cpp_port CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---------------------------------------------------------------------------
# Option B: no LLVM dev libs required.
# We parse/emit LLVM IR text ourselves; clang finishes lowering.
# ---------------------------------------------------------------------------

include_directories(${CMAKE_SOURCE_DIR})

# ir library (parser + writer)
add_library(ir STATIC
    ir/ll_parser.cpp
    ir/ll_writer.cpp
)

# opt library (optimization passes)
add_library(opt_passes STATIC
    opt/alg_opt.cpp
)
target_include_directories(opt_passes PUBLIC ${CMAKE_SOURCE_DIR})

# ir_opt_tool — reads .ll, applies our passes, writes .ll
add_executable(ir_opt_tool
    tools/ir_opt_tool.cpp
)
target_link_libraries(ir_opt_tool PRIVATE ir opt_passes)

# ---------------------------------------------------------------------------
# Placeholder: nothing to build yet — remove this message when first
# subdirectory is uncommented.
# ---------------------------------------------------------------------------
message(STATUS "cpp_port: no targets yet — uncomment subdirectories as phases complete.")
