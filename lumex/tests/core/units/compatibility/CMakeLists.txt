# Standalone Linux check. Only the current tree needs its submodules.
cmake_minimum_required(VERSION 3.16)
project(LumexCatalogEditions LANGUAGES CXX)

if(NOT EXISTS "${PREVIOUS_SOURCE_DIR}/lumex/core/units/LumexUnits")
    message(FATAL_ERROR "Set PREVIOUS_SOURCE_DIR to the v2.0.4.1 source root")
endif()
get_filename_component(_current "${CMAKE_CURRENT_SOURCE_DIR}/../../../../.." ABSOLUTE)
set(LUMEX_BUILD_APPLIED OFF)
set(LUMEX_BUILD_XML OFF)
set(LUMEX_BUILD_TESTS OFF)
set(LUMEX_BUILD_EXAMPLES OFF)
add_subdirectory("${_current}" lumexlib EXCLUDE_FROM_ALL)

# Isolate include paths. The previous object must not inherit a directory
# with current headers through a transitive dependency of lumex::units.
add_library(previous_catalog OBJECT CatalogEditions.cpp)
target_compile_definitions(previous_catalog PRIVATE LUMEX_TEST_PREVIOUS_CATALOG)
target_include_directories(previous_catalog PRIVATE "${PREVIOUS_SOURCE_DIR}")
add_library(current_catalog OBJECT CatalogEditions.cpp)
target_link_libraries(current_catalog PRIVATE lumex::units)
set_target_properties(previous_catalog current_catalog PROPERTIES
    CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)

enable_testing()
include("${_current}/cmake/LumexTestNames.cmake")
function(check_catalog_order first second)
    set(_target "${first}_first")
    add_executable(${_target}
        $<TARGET_OBJECTS:${first}_catalog> $<TARGET_OBJECTS:${second}_catalog>)
    target_link_libraries(${_target} PRIVATE lumex::units)
    lumex_test_name(_ctest_name "${_target}")
    add_test(NAME ${_ctest_name} COMMAND ${_target})
endfunction()

check_catalog_order(previous current)
check_catalog_order(current previous)
