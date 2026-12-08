# Fixture of cmake.consumer_protocol_generate and cmake.install_protocol_generate
# (see main.cpp, and install_protocol_generate/CMakeLists.txt which drives it).
#
# A consumer of lumex_protocol_generate: one description, one executable that
# includes the generated header. LUMEX_GENERATE_FROM:
#   embedded (default)  LumexLib is a subdirectory (the build tree of the
#                       library: the function comes from the checkout);
#   package             find_package (LumexLib) in LumexLib_DIR (an install
#                       prefix: the function and the script come from it).
# DESCRIPTION is the description (default: gauge.protocol.json here); CHECK_IN
# the header kept in the source tree (the build only checks it); PYTHON the
# interpreter to pass to the function; SECOND_DESCRIPTION a second description
# for the same target. The names of the targets are printed (status lines).

cmake_minimum_required(VERSION 3.16)
project(LumexProtocolGenerate LANGUAGES CXX)

set(LUMEX_GENERATE_FROM "embedded" CACHE STRING "embedded or package")
if(NOT DESCRIPTION)
    set(DESCRIPTION "${CMAKE_CURRENT_SOURCE_DIR}/gauge.protocol.json")
endif()

if(LUMEX_GENERATE_FROM STREQUAL "embedded")
    if(NOT LUMEX_SOURCE_DIR)
        message(FATAL_ERROR "pass -DLUMEX_SOURCE_DIR=<LumexLib checkout>")
    endif()
    set(LUMEX_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(LUMEX_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(LUMEX_BUILD_APPLIED OFF CACHE BOOL "" FORCE)
    set(LUMEX_BUILD_XML OFF CACHE BOOL "" FORCE)
    foreach(_opt
            ATOMIC BASE64 CIRCULAR_BUFFER ENVIRONMENT EXCEPTIONS FILESYSTEM FMT
            GENERATORS HAZARD_POINTER INTERPROCESS SMART_PTR STRING TEMPORARY TIME
            UNICODE)
        set(LUMEX_BUILD_${_opt} OFF CACHE BOOL "" FORCE)
    endforeach()
    foreach(_opt
            CONTRACTS CRC EXPECTED FRAMING MATH OPTIONAL PROTOCOL REFLECTION SPAN
            STRING_VIEW UTILITY)
        set(LUMEX_BUILD_${_opt} ON CACHE BOOL "" FORCE)
    endforeach()
    add_subdirectory("${LUMEX_SOURCE_DIR}" lumexlib)
else()
    find_package(LumexLib REQUIRED PATHS "${LumexLib_DIR}" NO_DEFAULT_PATH)
endif()

add_executable(protocol_generate_consumer main.cpp)
target_link_libraries(protocol_generate_consumer PRIVATE lumex::protocol)
set_target_properties(protocol_generate_consumer PROPERTIES
    CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
# The generated header holds no warning for a strict consumer.
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    target_compile_options(protocol_generate_consumer PRIVATE /W4 /WX)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(protocol_generate_consumer PRIVATE -Weverything
        -Wno-c++98-compat -Wno-c++98-compat-pedantic -Wno-padded
        -Wno-pre-c++14-compat -Wno-pre-c++17-compat -Wno-global-constructors
        -Wno-exit-time-destructors -Wno-weak-vtables -Werror)
else()
    target_compile_options(protocol_generate_consumer PRIVATE -Wall -Wextra
        -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast
        -Werror)
endif()

set(_call TARGET protocol_generate_consumer DESCRIPTION "${DESCRIPTION}"
    GENERATOR_TARGET _generator UPDATE_TARGET _update)
if(CHECK_IN)
    list(APPEND _call CHECK_IN "${CHECK_IN}")
endif()
if(PYTHON)
    list(APPEND _call PYTHON "${PYTHON}")
endif()
lumex_protocol_generate(${_call})
message(STATUS "lumex_protocol generator target: ${_generator}")
message(STATUS "lumex_protocol update target: ${_update}")
# SECOND_DESCRIPTION: a second description for the same target (the same file
# name in another directory is refused).
if(SECOND_DESCRIPTION)
    lumex_protocol_generate(TARGET protocol_generate_consumer
        DESCRIPTION "${SECOND_DESCRIPTION}")
endif()
