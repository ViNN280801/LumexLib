# Link C++11 and C++20 callers against the same CRC archive.
cmake_minimum_required(VERSION 3.16)
project(LumexCrcStaticConsumer LANGUAGES CXX)

if(NOT LUMEX_SOURCE_DIR)
    message(FATAL_ERROR "pass -DLUMEX_SOURCE_DIR=<LumexLib checkout>")
endif()

set(LUMEX_BUILD_APPLIED OFF CACHE BOOL "" FORCE)
set(LUMEX_BUILD_XML OFF CACHE BOOL "" FORCE)
set(LUMEX_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF)
add_subdirectory("${LUMEX_SOURCE_DIR}" lumexlib EXCLUDE_FROM_ALL)

get_target_property(_type LumexCore_crc TYPE)
get_target_property(_std LumexCore_crc CXX_STANDARD)
if(NOT _type STREQUAL "STATIC_LIBRARY" OR NOT _std STREQUAL "11")
    message(FATAL_ERROR "expected a C++11 CRC archive, got ${_type} at C++${_std}")
endif()
# Even in a unity build, the weak definitions must stay out of the catalogue.
set_target_properties(LumexCore_crc PROPERTIES UNITY_BUILD ON)

set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_library(crc_static_legacy OBJECT legacy.cpp)
target_link_libraries(crc_static_legacy PRIVATE lumex::crc)
set_target_properties(crc_static_legacy PROPERTIES CXX_STANDARD 11)

add_executable(crc_static_consumer main.cpp)
target_link_libraries(crc_static_consumer PRIVATE crc_static_legacy lumex::crc)
set_target_properties(crc_static_consumer PROPERTIES CXX_STANDARD 20)
