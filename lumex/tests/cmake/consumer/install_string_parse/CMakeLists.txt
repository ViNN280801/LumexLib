# Install only the number parser and its dependencies, then use the package.
cmake_minimum_required(VERSION 3.16)
project(InstallStringParse LANGUAGES CXX)

include("${LUMEX_SOURCE_DIR}/cmake/LumexModules.cmake")
set(_build "${CMAKE_BINARY_DIR}/lib")
set(_prefix "${CMAKE_BINARY_DIR}/prefix")
set(_modules EXPECTED MATH OPTIONAL SPAN STRING STRING_VIEW UTILITY)
set(_args -G "${CMAKE_GENERATOR}"
    "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
    "-DCMAKE_CXX_FLAGS=${CMAKE_CXX_FLAGS}"
    "-DCMAKE_INSTALL_PREFIX=${_prefix}" -DCMAKE_BUILD_TYPE=Release
    -DLUMEX_INSTALL=ON -DLUMEX_INSTALL_EXAMPLES=OFF -DLUMEX_INSTALL_BENCHMARKS=OFF
    -DLUMEX_BUILD_APPLIED=OFF -DLUMEX_BUILD_XML=OFF -DLUMEX_BUILD_SHARED_LIBS=OFF
    -DLUMEX_BUILD_TESTS=OFF -DLUMEX_BUILD_EXAMPLES=OFF -DLUMEX_BUILD_BENCHMARKS=OFF
    -DLUMEX_BUILD_DOCUMENTATION=OFF -DLUMEX_GENERATE_BUILD_INFO=OFF)
if(CMAKE_GENERATOR_PLATFORM)
    list(APPEND _args -A "${CMAKE_GENERATOR_PLATFORM}")
endif()
if(CMAKE_GENERATOR_TOOLSET)
    list(APPEND _args -T "${CMAKE_GENERATOR_TOOLSET}")
endif()
if(LUMEX_CLANG_STDLIB)
    list(APPEND _args "-DLUMEX_CLANG_STDLIB=${LUMEX_CLANG_STDLIB}")
endif()
foreach(_option IN LISTS LUMEX_CORE_MODULE_OPTIONS)
    string(REGEX REPLACE "^LUMEX_BUILD_" "" _module "${_option}")
    if(_module IN_LIST _modules)
        list(APPEND _args "-D${_option}=ON")
    else()
        list(APPEND _args "-D${_option}=OFF")
    endif()
endforeach()

function(_run)
    execute_process(COMMAND "${CMAKE_COMMAND}" ${ARGN} RESULT_VARIABLE _status)
    if(NOT _status EQUAL 0)
        message(FATAL_ERROR "LumexLib package step failed: ${ARGN}")
    endif()
endfunction()

_run(-S "${LUMEX_SOURCE_DIR}" -B "${_build}" ${_args})
_run(--build "${_build}" --config Release --target LumexCore_utility --parallel)
_run(--install "${_build}" --config Release)
find_package(LumexLib REQUIRED PATHS "${_prefix}" NO_DEFAULT_PATH)
if(TARGET lumex::fmt OR EXISTS "${_prefix}/include/lumex/core/string/parse/LumexNumberDiagnostics.hpp")
    message(FATAL_ERROR "the parser-only package unexpectedly contains diagnostics")
endif()

# Run C++11 and compile the same consumer at C++17 and, when available, C++23.
foreach(_std 11 17 23)
    if(NOT "cxx_std_${_std}" IN_LIST CMAKE_CXX_COMPILE_FEATURES AND _std GREATER 17)
        continue()
    endif()
    if(_std EQUAL 11)
        set(_target install_string_parse_consumer)
    else()
        set(_target install_string_parse_cxx${_std})
    endif()
    add_executable(${_target} main.cpp)
    set_target_properties(${_target} PROPERTIES
        CXX_STANDARD ${_std} CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    target_link_libraries(${_target} PRIVATE
        lumex::string lumex::string_view lumex::math lumex::expected)
    if(LUMEX_CLANG_STDLIB STREQUAL "LIBCXX")
        target_compile_options(${_target} PRIVATE -stdlib=libc++)
        target_link_options(${_target} PRIVATE -stdlib=libc++)
    endif()
    if(_std LESS 23)
        if(MSVC)
            target_compile_options(${_target} PRIVATE /EHs-c-)
            target_compile_definitions(${_target} PRIVATE _HAS_EXCEPTIONS=0)
        else()
            target_compile_options(${_target} PRIVATE -fno-exceptions -fno-rtti)
        endif()
    endif()
endforeach()
