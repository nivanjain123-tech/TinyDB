cmake_minimum_required(VERSION 3.16)
project(TinyDB
    VERSION 1.0.0
    DESCRIPTION "A lightweight SQL database engine built from scratch in C++17"
    LANGUAGES CXX
)

# ── C++17 Configuration ──────────────────────────────────────────────────────
# C++17 is required for std::variant, std::optional, structured bindings,
# std::shared_mutex, and if-constexpr — all used heavily throughout TinyDB.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# Enable strict warnings and ASan for Debug
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wpedantic")
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0 -fsanitize=address,undefined")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")

# Generate compile_commands.json for clang-tidy and IDE integration
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ── Compiler Warnings ─────────────────────────────────────────────────────────
# Treat warnings as errors in debug builds to catch issues early.
# These flags cover GCC, Clang, and are harmless on MSVC (which ignores them).
if(MSVC)
    add_compile_options(/W4 /WX)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
    # -Werror is intentionally omitted to avoid blocking builds during development.
    # Enable it in CI: cmake -DCMAKE_CXX_FLAGS="-Werror" ..
endif()

# ── Build Type Default ────────────────────────────────────────────────────────
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug" CACHE STRING "Build type" FORCE)
    message(STATUS "No build type specified, defaulting to Debug")
endif()

# ── Dependencies via FetchContent ─────────────────────────────────────────────
# FetchContent downloads dependencies at configure time, avoiding the need
# for system-installed packages. This makes the project truly self-contained.
include(FetchContent)

FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.14.0
    GIT_SHALLOW    TRUE          # Don't download full history
)

# Prevent GoogleTest from overriding our compiler/linker settings on Windows
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# ── Core Library ──────────────────────────────────────────────────────────────
add_subdirectory(src)

# ── Tests ─────────────────────────────────────────────────────────────────────
option(TINYDB_BUILD_TESTS "Build TinyDB test suite" ON)
if(TINYDB_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# ── Benchmarks ────────────────────────────────────────────────────────────────
option(TINYDB_BUILD_BENCHMARKS "Build TinyDB benchmarks" ON)
if(TINYDB_BUILD_BENCHMARKS)
    add_executable(tinydb_benchmark src/benchmark.cpp)
    target_link_libraries(tinydb_benchmark PRIVATE tinydb_lib)
endif()

# ── Summary ───────────────────────────────────────────────────────────────────
message(STATUS "")
message(STATUS "╔══════════════════════════════════════╗")
message(STATUS "║          TinyDB v${PROJECT_VERSION}            ║")
message(STATUS "╠══════════════════════════════════════╣")
message(STATUS "║  Build type:    ${CMAKE_BUILD_TYPE}")
message(STATUS "║  C++ compiler:  ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "║  Tests:         ${TINYDB_BUILD_TESTS}")
message(STATUS "║  Benchmarks:    ${TINYDB_BUILD_BENCHMARKS}")
message(STATUS "╚══════════════════════════════════════╝")
message(STATUS "")
