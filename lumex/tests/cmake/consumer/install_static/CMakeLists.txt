# Give the package a conflicting parent default. The Lumex option must win
# both for compilation and in the targets installed for a separate project.
cmake_minimum_required(VERSION 3.16)
project(InstallStatic LANGUAGES CXX)

include("${LUMEX_SOURCE_DIR}/cmake/LumexModules.cmake")
set(_build "${CMAKE_BINARY_DIR}/lib")
set(_prefix "${CMAKE_BINARY_DIR}/prefix")
set(_modules CONTRACTS CRC ENVIRONMENT EXPECTED FILESYSTEM LOGGER LOGGING MATH
    OPTIONAL SETTINGS SPAN STRING STRING_VIEW TIME UNICODE UTILITY)
set(_args -G "${CMAKE_GENERATOR}"
    "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
    "-DCMAKE_CXX_FLAGS=${CMAKE_CXX_FLAGS}"
    "-DCMAKE_INSTALL_PREFIX=${_prefix}" -DCMAKE_BUILD_TYPE=Release
    -DBUILD_SHARED_LIBS=ON -DLUMEX_BUILD_SHARED_LIBS=OFF
    -DLUMEX_BUILD_XML=ON -DLUMEX_LOGGER_CONFIG_FORMAT=JSON
    -DLUMEX_INSTALL=ON -DLUMEX_INSTALL_EXAMPLES=OFF -DLUMEX_INSTALL_BENCHMARKS=OFF
    -DLUMEX_BUILD_TESTS=OFF -DLUMEX_BUILD_EXAMPLES=OFF -DLUMEX_BUILD_BENCHMARKS=OFF
    -DLUMEX_BUILD_DOCUMENTATION=OFF -DLUMEX_GENERATE_BUILD_INFO=OFF)
if(MSVC)
    list(APPEND _args -DLUMEX_WERROR=ON)
endif()
if(CMAKE_GENERATOR_PLATFORM)
    list(APPEND _args -A "${CMAKE_GENERATOR_PLATFORM}")
endif()
if(CMAKE_GENERATOR_TOOLSET)
    list(APPEND _args -T "${CMAKE_GENERATOR_TOOLSET}")
endif()
foreach(_option IN LISTS LUMEX_CORE_MODULE_OPTIONS LUMEX_APPLIED_MODULE_OPTIONS)
    string(REGEX REPLACE "^LUMEX_BUILD_" "" _module "${_option}")
    if(_module IN_LIST _modules)
        list(APPEND _args "-D${_option}=ON")
    else()
        list(APPEND _args "-D${_option}=OFF")
    endif()
endforeach()

function(_run)
    execute_process(COMMAND "${CMAKE_COMMAND}" ${ARGN} RESULT_VARIABLE _status)
    if(NOT _status STREQUAL "0")
        message(FATAL_ERROR "Static package step failed (${_status}): ${ARGN}")
    endif()
endfunction()

_run(-S "${LUMEX_SOURCE_DIR}" -B "${_build}" ${_args})
# Preserve a caller's worker limit for the nested build.
if(NOT DEFINED ENV{CMAKE_BUILD_PARALLEL_LEVEL})
    set(ENV{CMAKE_BUILD_PARALLEL_LEVEL} 2)
endif()
_run(--build "${_build}" --config Release --target
    LumexCore_contracts LumexCore_crc LumexApplied_settings LumexApplied_logger)
_run(--install "${_build}" --config Release)

set(CMAKE_DISABLE_FIND_PACKAGE_nlohmann_json ON)
find_package(LumexLib REQUIRED PATHS "${_prefix}" NO_DEFAULT_PATH)
foreach(_module contracts crc settings logger utility xml)
    get_target_property(_type lumex::${_module} TYPE)
    get_target_property(_definitions lumex::${_module} INTERFACE_COMPILE_DEFINITIONS)
    if(NOT _type STREQUAL "STATIC_LIBRARY" OR NOT "LUMEX_STATIC" IN_LIST _definitions)
        message(FATAL_ERROR "lumex::${_module} does not expose static linkage")
    endif()
    get_target_property(_links lumex::${_module} INTERFACE_LINK_LIBRARIES)
    if(_links MATCHES "nlohmann_json")
        message(FATAL_ERROR "lumex::${_module} exposes a private header dependency")
    endif()
endforeach()
if(NOT EXISTS "${_prefix}/share/LumexLib/licenses/nlohmann/MIT.txt")
    message(FATAL_ERROR "Missing JSON license in the static package")
endif()

add_executable(install_static_consumer main.cpp)
set_target_properties(install_static_consumer PROPERTIES
    CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_link_libraries(install_static_consumer PRIVATE
    lumex::contracts lumex::crc lumex::settings lumex::xml)

# Keep the logger alone on this link line. Otherwise utility and settings
# can mask a missing import switch on the logger target.
add_executable(install_static_logger logger.cpp)
set_target_properties(install_static_logger PROPERTIES
    CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_link_libraries(install_static_logger PRIVATE lumex::logger)
