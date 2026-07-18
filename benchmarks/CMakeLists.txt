# ── TinyDB Benchmarks ─────────────────────────────────────────────────────────
# Benchmarks use a simple custom framework (no Google Benchmark dependency)
# to keep the build lightweight. Each benchmark outputs CSV data that can
# be visualized with the provided Python script.

file(GLOB BENCH_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/*_bench.cpp")

foreach(bench_source ${BENCH_SOURCES})
    get_filename_component(bench_name ${bench_source} NAME_WE)

    add_executable(${bench_name} ${bench_source})
    target_link_libraries(${bench_name} PRIVATE tinydb_lib)

    # Benchmarks should be built with optimizations for meaningful results
    target_compile_options(${bench_name} PRIVATE
        $<$<CONFIG:Release>:-O2>
        $<$<CONFIG:RelWithDebInfo>:-O2 -g>
    )
endforeach()
