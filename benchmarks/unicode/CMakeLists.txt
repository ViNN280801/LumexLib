cmake_minimum_required(VERSION 3.16)
project(LumexBenchmarksUnicode LANGUAGES CXX)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  find_package(LumexLib REQUIRED)
endif()
include(${CMAKE_CURRENT_LIST_DIR}/../common/Comparison.cmake)

if(WIN32)
  lumex_comparison(unicode Unicode)
else()
  message(STATUS "Skipping the Unicode comparison because it uses the Windows API")
endif()
