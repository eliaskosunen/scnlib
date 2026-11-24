if(SCN_MODULES)
    add_executable(scn_module_tests module_test.cpp module_test_layout.cpp)
    target_link_libraries(scn_module_tests PRIVATE scn_module scn_sanitizers)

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

add_custom_target(
    scn_stdin_test_prepare
    ALL
    COMMAND
        ${CMAKE_COMMAND} -E copy
        "${CMAKE_CURRENT_LIST_DIR}/stdin_test_runner.py"
        "${CMAKE_CURRENT_LIST_DIR}/stdin_test_input.txt"
        "${CMAKE_CURRENT_BINARY_DIR}"
    COMMENT "Copying stdin test runner"
)
add_custom_target(
    scn_stdin_parameterized_test_prepare
    ALL
    COMMAND
        ${CMAKE_COMMAND} -E copy
        "${CMAKE_CURRENT_LIST_DIR}/stdin_parameterized_test_runner.py"
        "${CMAKE_CURRENT_BINARY_DIR}"
    COMMENT "Copying stdin_parameterized test runner"
)
add_custom_target(
    scn_examples_test_prepare
    ALL
    COMMAND
        ${CMAKE_COMMAND} -E copy
        "${CMAKE_CURRENT_LIST_DIR}/examples_test_runner.py"
        "${CMAKE_CURRENT_BINARY_DIR}"
    COMMENT "Copying examples test runner"
)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_test(
        NAME scn_stdin_test
        COMMAND
            ${Python3_EXECUTABLE}
            "${CMAKE_CURRENT_BINARY_DIR}/stdin_test_runner.py"
    )

    add_test(
        NAME scn_stdin_parameterized_test
        COMMAND
            ${Python3_EXECUTABLE}
            "${CMAKE_CURRENT_BINARY_DIR}/stdin_parameterized_test_runner.py"
    )

    if(SCN_EXAMPLES)
        get_target_property(examples_bin_dir scn_example_1 BINARY_DIR)
        add_test(
            NAME scn_examples_test
            COMMAND
                ${Python3_EXECUTABLE}
                "${CMAKE_CURRENT_BINARY_DIR}/examples_test_runner.py"
                "${examples_bin_dir}"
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
