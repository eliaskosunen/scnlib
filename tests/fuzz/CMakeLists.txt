if(NOT SCN_FUZZING)
    return()
endif()

function(add_fuzzer name)
    add_executable(scn_fuzz_${name} fuzz.h ${name}_fuzz.cpp)
    target_link_libraries(scn_fuzz_${name} PRIVATE scn scn_internal)
    if(SCN_FUZZING_LDFLAGS)
        target_link_options(scn_fuzz_${name} PRIVATE ${SCN_FUZZING_LDFLAGS})
    else()
        target_link_libraries(scn_fuzz_${name} PRIVATE scn_fuzzer)
    endif()

    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        target_compile_options(
            scn_fuzz_${name}
            PRIVATE -Wno-missing-prototypes -Wno-exit-time-destructors
        )
    endif()
endfunction()

set(fuzzer_list "${CMAKE_CURRENT_LIST_DIR}/fuzzers.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${fuzzer_list}")
file(STRINGS "${fuzzer_list}" fuzzer_rows)
foreach(row IN LISTS fuzzer_rows)
    string(STRIP "${row}" row)
    if(row STREQUAL "" OR row MATCHES "^#")
        continue()
    endif()
    string(REGEX MATCH "^[^ \t]+" fuzzer_name "${row}")
    add_fuzzer(${fuzzer_name})
endforeach()

add_custom_target(
    scn_fuzz_prepare
    ALL
    COMMAND
        ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_LIST_DIR}/run-fuzz.sh"
        "${CMAKE_BINARY_DIR}/tests/fuzz"
    COMMENT "Copying fuzzer scripts"
)
