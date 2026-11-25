if(NOT SCN_TESTS)
    return()
endif()

function(make_scn_test_flags target)
    target_compile_options(
        ${target}
        PRIVATE
            $<$<CXX_COMPILER_ID:GNU>:
            -Wno-unused>
            $<$<CXX_COMPILER_ID:Clang>:
            -Wno-unused-variable
            -Wno-used-but-marked-unused
            -Wno-gnu-zero-variadic-macro-arguments
            -Wno-global-constructors
            -Wno-exit-time-destructors
            -Wno-weak-vtables>
    )
endfunction()

function(make_scn_test target)
    add_executable(${target} ${ARGN})

    target_link_libraries(
        ${target}
        PRIVATE ${SCN_GTEST_LIBRARIES} scn_sanitizers scn_coverage scn_internal
    )
    make_scn_test_flags(${target})
endfunction()

make_scn_test(
    scn_tests
    main.cpp
    all_headers_test.cpp
    args_test.cpp
    buffer_test.cpp
    char_test.cpp
    chrono_calendar_test.cpp
    chrono_datetime_components_test.cpp
    chrono_test.cpp
    chrono_time_point_test.cpp
    context_test.cpp
    custom_type_test.cpp
    error_test.cpp
    expected_test.cpp
    float_test.cpp
    format_string_parser_test.cpp
    format_string_test.cpp
    integer_test.cpp
    input_map_test.cpp
    istream_scanner_test.cpp
    memory_test.cpp
    ranges_polyfill_test.cpp
    ranges_test.cpp
    regex_test.cpp
    result_test.cpp
    scan_int_test.cpp
    scan_test.cpp
    sources/differential_source_suite.h
    sources/differential_source_test.cpp
    sources/interactive_pipe_test.cpp
    sources/interactive_source_suite.h
    sources/interactive_source_test.cpp
    sources/istream_source_test.cpp
    sources/source_test.cpp
    sources/streambuf_test.cpp
    sources/wrapper_contract_test.cpp
    standalone_fwd_include_test.cpp
    standalone_scan_include_test.cpp
    string_charset_test.cpp
    string_escaped_test.cpp
    string_test.cpp
    string_view_test.cpp
    unicode_test.cpp
    width_precision_test.cpp
    xchar_test.cpp
)
add_test(NAME scn_tests COMMAND scn_tests)

make_scn_test(
    scn_impl_tests
    main.cpp
    impl_tests/bits_test.cpp
    impl_tests/bounded_range_test.cpp
    impl_tests/contiguous_range_factory_test.cpp
    impl_tests/file_buffer_mocks.h
    impl_tests/file_buffer_test.cpp
    impl_tests/file_test.cpp
    impl_tests/find_fast_test.cpp
    impl_tests/function_ref_test.cpp
    impl_tests/ranges_util_test.cpp
    impl_tests/read_algorithms_test.cpp
    impl_tests/transcode_test.cpp
    impl_tests/whitespace_skip_test.cpp
    impl_tests/reader_test_common.h
    impl_tests/bool_reader_test.cpp
    impl_tests/float_reader_test.cpp
    impl_tests/string_reader_test.cpp
    impl_tests/float_conversion_test.h
    impl_tests/float_conversion_test.cpp
    impl_tests/float_conversion_test.impl_custom.cpp
    impl_tests/float_conversion_test.impl_fast_float.cpp
    impl_tests/float_conversion_test.impl_from_chars.cpp
    impl_tests/float_conversion_test.impl_strtod.cpp
    impl_tests/integer_reader_test.h
    impl_tests/integer_reader_test.impl_narrow_classic.cpp
    impl_tests/integer_reader_test.impl_narrow_localized.cpp
    impl_tests/integer_reader_test.impl_wide_classic.cpp
    impl_tests/integer_reader_test.impl_wide_localized.cpp
)
# Tests the deprecated C FILE* sources on purpose. MSVC and clang-cl report the
# deprecation inside scn/scan.h, where the pragmas in the test can't disable it.
if(MSVC)
    set_source_files_properties(
        impl_tests/file_test.cpp
        sources/stdin_file_test.cpp
        sources/wrapper_contract_test.cpp
        PROPERTIES
            COMPILE_OPTIONS
                $<IF:$<CXX_COMPILER_ID:MSVC>,/wd4996,-Wno-deprecated-declarations>
    )
endif()
# glibc and musl have fopencookie, which InterruptedFileTest uses to make a FILE
# that is interrupted in the middle
include(CheckCXXSymbolExists)
check_cxx_symbol_exists(fopencookie "cstdio" SCN_TEST_HAS_FOPENCOOKIE)
target_compile_definitions(
    scn_impl_tests
    PRIVATE
        SCN_TEST_HAS_FOPENCOOKIE=$<BOOL:${SCN_TEST_HAS_FOPENCOOKIE}>
        SCN_TEST_UNICODE_TXT="${PROJECT_SOURCE_DIR}/benchmark/runtime/string/unicode.txt"
)
add_test(NAME scn_impl_tests COMMAND scn_impl_tests)

# pragma ignores seem to not always work for overflowing literals
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set_source_files_properties(
        impl_tests/float_reader_test.cpp
        PROPERTIES COMPILE_OPTIONS -Wno-overflow
    )
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set_source_files_properties(
        impl_tests/float_reader_test.cpp
        PROPERTIES COMPILE_OPTIONS -Wno-literal-range
    )
endif()

if(SCN_TESTS_LOCALIZED)
    make_scn_test(
        scn_localized_tests
        main.cpp
        localized_tests/localized_chrono_test.cpp
    )
    add_test(NAME scn_localized_tests COMMAND scn_localized_tests)
endif()

make_scn_test(scn_stdin_file_test main.cpp sources/stdin_file_test.cpp)
add_test(NAME scn_stdin_file_test COMMAND scn_stdin_file_test)

scn_set_test_timeouts()

add_subdirectory(standalone)
add_subdirectory(compilefail_tests)
