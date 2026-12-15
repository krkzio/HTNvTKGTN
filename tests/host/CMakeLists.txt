# Host (PC) unit tests, built with Ubuntu's gcc. Pure-C firmware modules
# (filter.c, fsm.c, alrt_frame.c) are compiled from FW_MAIN_DIR from P2 on.
cmake_minimum_required(VERSION 3.20)
project(host_tests C)

enable_testing()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Werror)

set(FW_MAIN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../firmware_esp32_cam/main")

# Shared test counters, defined once and linked into every test program.
add_library(test_util STATIC test_util.c)
target_include_directories(test_util PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# add_host_test(<name> <source>...): build one test program and register it with ctest.
function(add_host_test name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE test_util)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

add_host_test(test_smoke test_smoke.c)
