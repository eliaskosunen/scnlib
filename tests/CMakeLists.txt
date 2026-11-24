# CTest fails a test that runs longer than this many seconds, as a hung test.
# The slowest test takes about 2 s, and sanitizers or QEMU slow tests down by
# one to two orders of magnitude.
set(SCN_TEST_TIMEOUT 300)

# Sets the timeout of every test registered in the current directory.
# Call this at the end of each directory that registers tests,
# so that it sees all of them.
function(scn_set_test_timeouts)
    get_property(tests DIRECTORY PROPERTY TESTS)
    if(tests)
        set_tests_properties(${tests} PROPERTIES TIMEOUT ${SCN_TEST_TIMEOUT})
    endif()
endfunction()

add_subdirectory(unittests)
add_subdirectory(fuzz)
