# ── TinyDB Tests ──────────────────────────────────────────────────────────────
# Each *_test.cpp file becomes its own test executable, registered with CTest.
# This allows running individual test suites independently:
#   ctest -R lexer       # run only lexer tests
#   ctest -R buffer      # run only buffer pool tests
#   ctest --verbose      # run all with output

file(GLOB_RECURSE TEST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp")

foreach(test_source ${TEST_SOURCES})
    # Derive test name from filename: lexer_test.cpp → lexer_test
    get_filename_component(test_name ${test_source} NAME_WE)

    add_executable(${test_name} ${test_source})
    target_link_libraries(${test_name}
        PRIVATE
            tinydb_lib
            GTest::gtest_main   # Provides main() for GoogleTest
    )

    # Register with CTest so `ctest` discovers it
    add_test(NAME ${test_name} COMMAND ${test_name})

    # Set a working directory so tests can create temp files without polluting
    # the source tree
    set_tests_properties(${test_name} PROPERTIES
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/test_output"
    )
endforeach()

# Create the test output directory
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/test_output")
