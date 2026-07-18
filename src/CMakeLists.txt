# ── TinyDB Core Library ───────────────────────────────────────────────────────
# All source files are compiled into a single static library.
# This avoids circular dependency issues between modules and simplifies linking.

# Collect all .cpp files recursively from the src/ tree.
# GLOB_RECURSE is acceptable here because we control the source tree layout.
# In larger projects, explicit file lists are preferred to avoid CMake
# re-configuration issues — but for an educational project, the convenience
# of auto-discovery outweighs that concern.
file(GLOB_RECURSE TINYDB_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/lexer/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/parser/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/planner/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/optimizer/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/executor/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/storage/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/page/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/buffer/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/catalog/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/transaction/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/index/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/cli/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/utils/*.cpp"
)

add_library(tinydb_lib STATIC ${TINYDB_SOURCES})

# Public include path — anyone linking against tinydb_lib gets the headers.
target_include_directories(tinydb_lib
    PUBLIC
        ${PROJECT_SOURCE_DIR}/include
)

# The library needs threading support for std::mutex, std::shared_mutex.
find_package(Threads REQUIRED)
target_link_libraries(tinydb_lib PUBLIC Threads::Threads)

# ── Main Executable ───────────────────────────────────────────────────────────
add_executable(tinydb "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp")
target_link_libraries(tinydb PRIVATE tinydb_lib)
