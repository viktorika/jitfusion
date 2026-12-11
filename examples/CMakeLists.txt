cmake_minimum_required(VERSION 3.10)
project(jitfusion_examples LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(jitfusion CONFIG REQUIRED)
find_program(LLVM_CONFIG llvm-config)
if(NOT LLVM_CONFIG)
    message(FATAL_ERROR "Put the matching LLVM installation's llvm-config on PATH")
endif()
execute_process(COMMAND ${LLVM_CONFIG} --libdir
    OUTPUT_VARIABLE LLVM_LIBRARY_DIR OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE LLVM_CONFIG_RESULT)
if(NOT LLVM_CONFIG_RESULT EQUAL 0)
    message(FATAL_ERROR "llvm-config --libdir failed")
endif()
link_directories("${LLVM_LIBRARY_DIR}")

set(expected_exec_engine "200")
set(expected_batch_exec_engine "10 20 1.5")
set(expected_athena_expression "42")
set(expected_athena_pipeline "20 0")
set(expected_string_list "Ada! 2 3 4")
set(expected_arena_list "1 2 3 4")
set(expected_save_load "42")

enable_testing()
foreach(example exec_engine batch_exec_engine athena_expression athena_pipeline string_list arena_list save_load)
    add_executable(${example}_example ${example}.cc)
    if(example STREQUAL "exec_engine" OR example STREQUAL "batch_exec_engine"
            OR example STREQUAL "arena_list" OR example STREQUAL "save_load")
        target_link_libraries(${example}_example PRIVATE jitfusion::jitfusion)
    else()
        target_link_libraries(${example}_example PRIVATE jitfusion::athena)
    endif()
    add_test(NAME ${example}
        COMMAND "${CMAKE_COMMAND}"
            "-DEXECUTABLE=$<TARGET_FILE:${example}_example>"
            "-DEXPECTED_OUTPUT=${expected_${example}}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/check_output.cmake")
endforeach()
