if(SCN_MODULES)
    add_executable(scn_module_tests module_test.cpp module_test_layout.cpp)
    target_link_libraries(scn_module_tests PRIVATE scn_module scn_sanitizers)
    target_compile_options(scn_module_tests PRIVATE ${SCN_UTF8_FLAGS})

    target_uses_extensions(scn_module use_stdext)
    set_target_properties(
        scn_module_tests
        PROPERTIES
            CXX_SCAN_FOR_MODULES ${SCN_USE_CMAKE_MODULES}
            CXX_EXTENSIONS ${use_stdext}
    )

    make_scn_test_flags(scn_module)

    add_test(NAME scn_module_tests COMMAND scn_module_tests)
endif()

# This test doesn't use GTest, because GTest isn't built with `_GLIBCXX_DEBUG`,
# and libstdc++'s debug mode isn't ABI-compatible with its normal mode.
# The definition only has an effect with libstdc++.
add_executable(scn_glibcxx_debug_test glibcxx_debug_test.cpp)
target_link_libraries(
    scn_glibcxx_debug_test
    PRIVATE scn_sanitizers scn_coverage scn_internal
)
target_compile_definitions(scn_glibcxx_debug_test PRIVATE _GLIBCXX_DEBUG)
make_scn_test_flags(scn_glibcxx_debug_test)
add_test(NAME scn_glibcxx_debug_test COMMAND scn_glibcxx_debug_test)

make_scn_test(scn_stdin_test ../main.cpp stdin_test.cpp)

make_scn_test(scn_stdin_parameterized_test stdin_parameterized_test.cpp)

# Tests the deprecated C FILE* sources on purpose. MSVC and clang-cl report the
# deprecation inside scn/scan.h, where the pragmas in the test can't disable it.
if(MSVC)
    target_compile_options(
        scn_stdin_parameterized_test
        PRIVATE
            $<IF:$<CXX_COMPILER_ID:MSVC>,/wd4996,-Wno-deprecated-declarations>
    )
endif()

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_test(
        NAME scn_stdin_test
        COMMAND
            ${Python3_EXECUTABLE}
            "${CMAKE_CURRENT_LIST_DIR}/stdin_test_runner.py"
            $<TARGET_FILE:scn_stdin_test>
    )

    add_test(
        NAME scn_stdin_parameterized_test
        COMMAND
            ${Python3_EXECUTABLE}
            "${CMAKE_CURRENT_LIST_DIR}/stdin_parameterized_test_runner.py"
            $<TARGET_FILE:scn_stdin_parameterized_test>
    )

    if(SCN_EXAMPLES)
        add_test(
            NAME scn_examples_test
            COMMAND
                ${Python3_EXECUTABLE}
                "${CMAKE_CURRENT_LIST_DIR}/examples_test_runner.py"
                $<TARGET_FILE_DIR:scn_example_1>
        )
    else()
        message(
            STATUS
            "scn_examples_test disabled, because SCN_EXAMPLES is OFF"
        )
    endif()
else()
    message(
        WARNING
        "python3 not found, scn_stdin_test and scn_examples_test not added to CTest"
    )
endif()

scn_set_test_timeouts()
