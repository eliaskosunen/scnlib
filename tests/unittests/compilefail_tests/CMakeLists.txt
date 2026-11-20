include(icm_build_failure_testing)

set(buildfail_sources
    alignment_in_format_string.cpp
    array_argument.cpp
    character_pointer_source.cpp
    charset_backslash_escape.cpp
    charset_class.cpp
    charset_reversed_range.cpp
    charset_unterminated.cpp
    code_point_with_character_presentation.cpp
    const_argument.cpp
    escaped_presentation_on_character_with_precision.cpp
    escaped_presentation_on_string_view.cpp
    escaped_presentation_on_string_with_width.cpp
    integer_base_leading_zero.cpp
    integer_with_string_presentation.cpp
    invalid_unicode_in_format_string.cpp
    letters_in_argument_id.cpp
    locale_flag_with_locale_disabled.cpp
    locale_flag_with_string.cpp
    locked_stdin_file_dereference_rvalue.cpp
    locked_stdin_file_string_view_source.cpp
    negative_argument_id.cpp
    precision_leading_zero.cpp
    precision_without_digits.cpp
    precision_zero.cpp
    reference_argument.cpp
    regex_disabled.cpp
    scan_int_exhaustive_valid_unsupported_type.cpp
    scan_int_unsupported_type.cpp
    string_character_presentation_wide_string_from_narrow_source.cpp
    string_unicode_presentation_without_width.cpp
    string_view_non_contiguous_source.cpp
    unterminated_argument_id.cpp
    unicode_presentation_on_character.cpp
    unterminated_format_specifier.cpp
    usertype_non_contiguous_source.cpp
    wchar_from_narrow_source.cpp
    wchar_from_narrow_source_with_character_presentation.cpp
    wchar_from_narrow_source_with_scan_value.cpp
    width_leading_zero.cpp
    width_on_bool.cpp
    width_on_character.cpp
    width_on_code_point.cpp
    width_zero.cpp
)
if(NOT SCN_DISABLE_TYPE_DOUBLE)
    list(APPEND buildfail_sources float_format_unsupported_without_strtod.cpp)
endif()
if(NOT SCN_DISABLE_IOSTREAM)
    list(
        APPEND buildfail_sources
        custom_traits_istream_source.cpp
        ifstream_source.cpp
        plain_istream_source.cpp
        rvalue_scan_istream_source.cpp
    )
endif()
if(NOT SCN_DISABLE_CHRONO)
    list(
        APPEND buildfail_sources
        chrono_missing_field.cpp
        chrono_time_point_day_of_year.cpp
        chrono_time_point_time_zone_name.cpp
    )
endif()
if(NOT SCN_DISABLE_REGEX)
    list(
        APPEND buildfail_sources
        regex_empty.cpp
        regex_flag_invalid.cpp
        regex_flag_multiple.cpp
        regex_invalid_encoding.cpp
        regex_no_presentation.cpp
        regex_unterminated.cpp
        regex_wide_strings.cpp
    )
endif()

if(
    SCN_CXX_FRONTEND STREQUAL "GNU"
    AND NOT (
        CMAKE_CXX_COMPILER_ID STREQUAL "GNU"
        AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9.0
    )
)
    # gcc pre-9 has weird error messages
    icm_add_multiple_build_failure_tests(
        SOURCES ${buildfail_sources}
        PREFIX scn-compilefail
        LIBRARIES scn
    )
    # Look for the messages in the diagnostics themselves,
    # not in the source code snippets shown with them
    foreach(source ${buildfail_sources})
        get_filename_component(source_name ${source} NAME_WE)
        target_compile_options(
            scn-compilefail-${source_name}-test
            PRIVATE
                $<IF:$<CXX_COMPILER_ID:GNU>,-fno-diagnostics-show-caret,-fno-caret-diagnostics>
        )
    endforeach()

    if(
        CMAKE_CXX_COMPILER_ID STREQUAL "GNU"
        AND NOT SCN_DISABLE_LITERAL_ENCODING_CHECK
    )
        # The headers require a UTF-8 ordinary literal encoding, unless
        # SCN_DISABLE_LITERAL_ENCODING_CHECK is defined to 1
        icm_add_multiple_build_failure_tests(
            SOURCES literal_encoding_not_utf8.cpp
            PREFIX scn-compilefail
            LIBRARIES scn
        )
        target_compile_options(
            scn-compilefail-literal_encoding_not_utf8-test
            PRIVATE -fexec-charset=ISO-8859-1 -fno-diagnostics-show-caret
        )

        add_executable(
            scn-literal-encoding-check-disabled
            literal_encoding_check_disabled.cpp
        )
        target_link_libraries(scn-literal-encoding-check-disabled PRIVATE scn)
        target_compile_options(
            scn-literal-encoding-check-disabled
            PRIVATE -fexec-charset=ISO-8859-1
        )
        set_target_properties(
            scn-literal-encoding-check-disabled
            PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE
        )
        add_test(
            NAME scn-literal-encoding-check-disabled
            COMMAND
                ${CMAKE_COMMAND} --build . --target
                scn-literal-encoding-check-disabled --config $<CONFIG>
            WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        )
    endif()
else()
    # We expect the error messages to contain the call to on_error("..."),
    # which contains the library error message.
    # Seemingly, only gcc and clang do that.
    message(
        STATUS
        "Compiler frontend not gcc or clang -- build failure tests don't check the compiler output"
    )
    foreach(source ${buildfail_sources})
        get_filename_component(source_name ${source} NAME_WE)
        icm_add_build_failure_test(
            NAME
            scn-compilefail-${source_name}
            LIBRARIES
            scn
            SOURCES
            ${source}
        )
        # The headers require a UTF-8 ordinary literal encoding
        target_compile_options(
            scn-compilefail-${source_name}-test
            PRIVATE ${SCN_UTF8_FLAGS}
        )
    endforeach()
endif()

# Each of these tests runs a build in the build directory of the project.
# Concurrent builds there corrupt Ninja's log, and relink the library while
# another build reads it, so run them one at a time under `ctest -j`.
get_property(build_tree_tests DIRECTORY PROPERTY TESTS)
if(build_tree_tests)
    set_tests_properties(
        ${build_tree_tests}
        PROPERTIES RESOURCE_LOCK scn_build_tree
    )
endif()

scn_set_test_timeouts()
