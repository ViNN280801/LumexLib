# Standalone to keep Folly outside LumexLib's recursive target configuration.
cmake_minimum_required(VERSION 3.16)
project(LumexHazardPointerFolly LANGUAGES CXX)

set(LUMEX_HAZARD_POINTER_BENCH_FOLLY_DIR "" CACHE PATH "Folly source checkout")
get_filename_component(_checkout "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
set(LUMEX_SOURCE_DIR "${_checkout}" CACHE PATH "LumexLib source checkout")
set(_engine "${LUMEX_SOURCE_DIR}/lumex/core/hazard_pointer/engine/LumexHazardPointerDomain.cpp")
if(NOT EXISTS "${_engine}")
    message(FATAL_ERROR "Pass -DLUMEX_SOURCE_DIR=<LumexLib checkout>")
endif()
if(NOT EXISTS "${LUMEX_HAZARD_POINTER_BENCH_FOLLY_DIR}/folly/synchronization/Hazptr.h")
    message(FATAL_ERROR "Pass -DLUMEX_HAZARD_POINTER_BENCH_FOLLY_DIR=<Folly checkout>")
endif()

set(CMAKE_CXX_EXTENSIONS OFF)
set(BUILD_SHARED_LIBS OFF)
set(LUMEX_BUILD_SHARED_LIBS OFF)
set(LUMEX_BUILD_APPLIED OFF)
set(LUMEX_BUILD_XML OFF)
add_subdirectory("${LUMEX_SOURCE_DIR}" lumexlib EXCLUDE_FROM_ALL)

# Folly otherwise inherits a language mode supplied on the command line
# and can download missing dependencies. Scope both choices to its build.
function(add_folly_hazptr)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(FETCHCONTENT_FULLY_DISCONNECTED ON)
    set(FOLLY_BUILD_OPENSSL OFF)
    add_subdirectory("${LUMEX_HAZARD_POINTER_BENCH_FOLLY_DIR}" folly EXCLUDE_FROM_ALL)
endfunction()
add_folly_hazptr()
if(NOT TARGET folly_synchronization_hazptr)
    message(FATAL_ERROR "This comparison needs Folly's folly_synchronization_hazptr target")
endif()

# The regular LumexLib library pins its engine to C++11. Compile that same
# translation unit here instead and link only its dependencies.
find_package(Threads REQUIRED)
add_executable(LumexHazardPointerFollyBenchmark bench_folly.cpp "${_engine}")
target_compile_definitions(LumexHazardPointerFollyBenchmark PRIVATE
    LUMEX_BENCH_COMPILER="${CMAKE_CXX_COMPILER_ID}-${CMAKE_CXX_COMPILER_VERSION}"
    LUMEX_BENCH_CONFIG="$<CONFIG>")
target_link_libraries(LumexHazardPointerFollyBenchmark PRIVATE
    lumex::utility lumex::span Threads::Threads folly_synchronization_hazptr)
set_target_properties(LumexHazardPointerFollyBenchmark PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")

enable_testing()
add_test(NAME hazard_pointer.folly.adapters COMMAND LumexHazardPointerFollyBenchmark --check)
find_package(Python3 3.8 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME hazard_pointer.folly.runner
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/../test_folly.py"
                "$<TARGET_FILE:LumexHazardPointerFollyBenchmark>")
endif()
