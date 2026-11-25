cmake_minimum_required(VERSION 3.14)

project(scn-consumer-library CXX)

find_package(scn CONFIG REQUIRED)

add_executable(scn-consumer-library main.cpp)
target_link_libraries(scn-consumer-library PRIVATE scn::scn)

# The scnlib headers require an ordinary literal encoding of UTF-8,
# which MSVC doesn't use by default.
if(MSVC)
    target_compile_options(scn-consumer-library PRIVATE /utf-8)
endif()
