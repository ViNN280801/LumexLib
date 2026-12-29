# Fixture of cmake.install_protocol_generate.
#
# lumex_protocol_generate from an INSTALLED package. While configuring, it
# installs LumexLib (the protocol module and what it needs) into a prefix,
# moves the prefix (the package is relocatable: the script and the headers are
# found from the config file), removes the old one and drives the consumer
# project ../protocol_generate as a project of its own, in the package mode:
#   - build and run: the header is generated, compiles in a strict consumer
#     at C++11 and the program finds what the description says;
#   - a second build changes nothing (the time stamp of the header stays);
#   - an edited description writes the header again;
#   - a broken description fails the build with a line "file:line:col: error";
#   - CHECK_IN: a missing or stale header fails the build, the update target
#     writes it, then the build passes;
#   - a row named like a platform macro is refused (the list of names is found
#     in the package);
#   - a description that does not exist stops the configure;
#   - the function says which targets it made (GENERATOR_TARGET, UPDATE_TARGET)
#     and the update target is the documented one;
#   - a PYTHON that does not exist stops the configure with the message of the
#     function (no interpreter at all gives the same message);
#   - two descriptions of the same file name for one target are refused with a
#     message of the function.

cmake_minimum_required(VERSION 3.16)
project(InstallProtocolGenerate LANGUAGES CXX)

if(NOT LUMEX_SOURCE_DIR)
    message(FATAL_ERROR "pass -DLUMEX_SOURCE_DIR=<LumexLib checkout>")
endif()
if(NOT Python3_EXECUTABLE)
    find_package(Python3 3.8 COMPONENTS Interpreter QUIET)
endif()
if(NOT Python3_EXECUTABLE)
    message(STATUS "LUMEX_CONSUMER_SKIP: no Python 3.8 interpreter")
    return()
endif()

set(_work "${CMAKE_BINARY_DIR}/w")
set(_lumex_build "${_work}/lumexlib-build")
set(_prefix_first "${_work}/prefix-first")
set(_prefix "${_work}/prefix")
file(REMOVE_RECURSE "${_work}")
file(MAKE_DIRECTORY "${_work}")

# _run(<what> [EXPECT_FAIL <regex>] <command>...): runs the command, stops with
# the tail of its output when it fails (or, with EXPECT_FAIL, when it does not,
# or the output does not match). The output is in _out.
function(_run what)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "EXPECT_FAIL" "")
    execute_process(
        COMMAND ${ARG_UNPARSED_ARGUMENTS}
        RESULT_VARIABLE _rc
        OUTPUT_VARIABLE _text
        ERROR_VARIABLE _text
    )
    set(_out "${_text}" PARENT_SCOPE)
    string(LENGTH "${_text}" _length)
    if(_length GREATER 6000)
        math(EXPR _from "${_length} - 6000")
        string(SUBSTRING "${_text}" ${_from} -1 _tail)
    else()
        set(_tail "${_text}")
    endif()
    if(ARG_EXPECT_FAIL)
        if(_rc EQUAL 0)
            message(FATAL_ERROR "${what} was expected to fail:\n${_tail}")
        endif()
        # CMake wraps a long message at some column: match the text on one line.
        string(REGEX REPLACE "[ \n]+" " " _flat "${_text}")
        if(NOT _flat MATCHES "${ARG_EXPECT_FAIL}")
            message(FATAL_ERROR
                "${what} failed, but not as expected (${ARG_EXPECT_FAIL}):\n${_tail}")
        endif()
    elseif(NOT _rc EQUAL 0)
        message(FATAL_ERROR "${what} failed (${_rc}):\n${_tail}")
    endif()
endfunction()

set(_generator -G "${CMAKE_GENERATOR}")
if(CMAKE_GENERATOR_PLATFORM)
    list(APPEND _generator -A "${CMAKE_GENERATOR_PLATFORM}")
endif()
if(CMAKE_GENERATOR_TOOLSET)
    list(APPEND _generator -T "${CMAKE_GENERATOR_TOOLSET}")
endif()
set(_compiler "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}" -DCMAKE_BUILD_TYPE=Release)
if(NOT "${CMAKE_CXX_FLAGS}" STREQUAL "")
    list(APPEND _compiler "-DCMAKE_CXX_FLAGS=${CMAKE_CXX_FLAGS}")
endif()
if(NOT "${LUMEX_CLANG_STDLIB}" STREQUAL "")
    list(APPEND _compiler "-DLUMEX_CLANG_STDLIB=${LUMEX_CLANG_STDLIB}")
endif()
if(NOT "${CMAKE_BUILD_RPATH}" STREQUAL "")
    string(REPLACE ";" "\;" _rpath "${CMAKE_BUILD_RPATH}")
    list(APPEND _compiler "-DCMAKE_BUILD_RPATH=${_rpath}")
endif()
if(CMAKE_C_COMPILER)
    list(APPEND _compiler "-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}")
endif()

# --- LumexLib: the protocol module and what it needs, installed ------------
set(_modules CONTRACTS CRC EXPECTED FRAMING MATH OPTIONAL PROTOCOL REFLECTION
    SPAN STRING_VIEW UTILITY)
set(_lumex_args "-DPython3_EXECUTABLE=${Python3_EXECUTABLE}"
    "-DCMAKE_INSTALL_PREFIX=${_prefix_first}" -DCMAKE_INSTALL_LIBDIR=lib
    -DLUMEX_INSTALL=ON -DLUMEX_BUILD_TESTS=OFF -DLUMEX_BUILD_EXAMPLES=OFF
    -DLUMEX_BUILD_BENCHMARKS=OFF -DLUMEX_BUILD_DOCUMENTATION=OFF
    -DLUMEX_GENERATE_BUILD_INFO=OFF -DLUMEX_BUILD_CORE=ON
    -DLUMEX_BUILD_APPLIED=OFF -DLUMEX_BUILD_XML=OFF -DLUMEX_BUILD_SHARED_LIBS=ON)
include("${LUMEX_SOURCE_DIR}/cmake/LumexModules.cmake")
foreach(_option IN LISTS LUMEX_CORE_MODULE_OPTIONS)
    string(REGEX REPLACE "^LUMEX_BUILD_" "" _name "${_option}")
    if(_name IN_LIST _modules)
        list(APPEND _lumex_args "-D${_option}=ON")
    else()
        list(APPEND _lumex_args "-D${_option}=OFF")
    endif()
endforeach()
_run("LumexLib configure"
    "${CMAKE_COMMAND}" -S "${LUMEX_SOURCE_DIR}" -B "${_lumex_build}"
    ${_generator} ${_compiler} ${_lumex_args})
# The libraries one by one (the ALL targets of LumexLib write into the
# checkout): the names of the generator's target listing.
execute_process(
    COMMAND "${CMAKE_COMMAND}" --build "${_lumex_build}" --target help
    RESULT_VARIABLE _rc OUTPUT_VARIABLE _listing ERROR_VARIABLE _listing)
if(NOT _rc EQUAL 0)
    message(STATUS "LUMEX_CONSUMER_SKIP: the generator '${CMAKE_GENERATOR}' has no "
        "target listing (--target help)")
    return()
endif()
string(REGEX MATCHALL "(^|\n)(\\.\\.\\. )?LumexCore_[A-Za-z0-9_]*" _listed "${_listing}")
set(_targets "")
foreach(_line IN LISTS _listed)
    string(REGEX REPLACE "^[\n]?(\\.\\.\\. )?" "" _name "${_line}")
    list(APPEND _targets "${_name}")
endforeach()
list(REMOVE_DUPLICATES _targets)
if(NOT _targets)
    message(FATAL_ERROR "no library target in the listing:\n${_listing}")
endif()
_run("LumexLib build" "${CMAKE_COMMAND}" --build "${_lumex_build}"
    --config Release --target ${_targets})
_run("LumexLib install" "${CMAKE_COMMAND}" --install "${_lumex_build}"
    --config Release)

# --- the package carries the generator and the function -------------------
foreach(_file share/lumex/tools/lumex_protocol_gen.py
        share/lumex/tools/lumex-protocol-1.schema.json
        share/lumex/tools/lumex-protocol-1.xsd
        lib/cmake/LumexLib/LumexProtocolGenerate.cmake
        include/lumex/core/protocol/dsl/LumexProtocolPlatformMacros.hpp)
    if(NOT EXISTS "${_prefix_first}/${_file}")
        message(FATAL_ERROR "${_file} is missing from the package")
    endif()
endforeach()

# --- the package is relocatable ---------------------------------------------
file(COPY "${_prefix_first}/" DESTINATION "${_prefix}")
file(REMOVE_RECURSE "${_prefix_first}")
set(_package "${_prefix}/lib/cmake/LumexLib")

# The consumer's own executable is not configured by LumexLib: it finds the
# shared libraries of the package through the loader's path.
if(WIN32)
    set(_loader "PATH=${_prefix}/bin;$ENV{PATH}")
else()
    set(_loader "LD_LIBRARY_PATH=${_prefix}/lib")
    if(NOT "${CMAKE_BUILD_RPATH}" STREQUAL "")
        string(REPLACE ";" ":" _more "${CMAKE_BUILD_RPATH}")
        set(_loader "${_loader}:${_more}")
    endif()
endif()

# Keep the escaped separators of a multi-directory CMAKE_BUILD_RPATH.
set(_common ${_generator} "${_compiler}" "-DPython3_EXECUTABLE=${Python3_EXECUTABLE}"
    -DLUMEX_GENERATE_FROM=package "-DLumexLib_DIR=${_package}")
set(_source "${CMAKE_CURRENT_LIST_DIR}/../protocol_generate")

# A consumer build of <dir> with <description> (and a CHECK_IN header).
function(_consume dir description)
    set(_check_in "")
    if(ARGN)
        set(_check_in "-DCHECK_IN=${ARGN}")
    endif()
    _run("configure of the consumer ${dir}"
        "${CMAKE_COMMAND}" -S "${_source}" -B "${_work}/${dir}" ${_common}
        "-DDESCRIPTION=${description}" ${_check_in})
    set(_out "${_out}" PARENT_SCOPE)
endfunction()

function(_text_of path out)
    file(READ "${path}" _content)
    set(${out} "${_content}" PARENT_SCOPE)
endfunction()

function(_replace_in path from to)
    file(READ "${path}" _content)
    string(REPLACE "${from}" "${to}" _content "${_content}")
    file(WRITE "${path}" "${_content}")
endfunction()

function(_run_consumer dir)
    file(GLOB_RECURSE _exe LIST_DIRECTORIES false
        "${_work}/${dir}/protocol_generate_consumer"
        "${_work}/${dir}/protocol_generate_consumer.exe"
        "${_work}/${dir}/*/protocol_generate_consumer.exe")
    list(GET _exe 0 _exe)
    if(WIN32 AND dir STREQUAL "checked")
        # Exercise spaces and a final backslash even on a minimal host PATH.
        file(MAKE_DIRECTORY "${_work}/path with spaces")
        string(APPEND _loader ";${_work}/path with spaces\\")
    endif()
    # A Windows PATH can end in a backslash and cannot safely pass through
    # a CMake list. Pass the entire assignment as one quoted argument.
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env "${_loader}" "${_exe}"
        RESULT_VARIABLE _rc
        OUTPUT_VARIABLE _out
        ERROR_VARIABLE _out
    )
    if(NOT _rc STREQUAL "0" OR NOT _out MATCHES "the table of gauge.protocol.json works")
        message(FATAL_ERROR "the consumer of ${dir} failed (${_rc}):\n${_out}")
    endif()
endfunction()

# --- the descriptions --------------------------------------------------------
set(_description "${_work}/description/gauge.protocol.json")
file(COPY "${_source}/gauge.protocol.json" DESTINATION "${_work}/description")

# 1. Build and run; a second build changes nothing.
_consume(plain "${_description}")
string(MAKE_C_IDENTIFIER "protocol_generate_consumer_gauge.protocol.json" _id)
if(NOT _out MATCHES "lumex_protocol generator target: lumex_protocol_${_id}\n"
        OR NOT _out MATCHES "lumex_protocol update target: *\n")
    message(FATAL_ERROR "GENERATOR_TARGET or UPDATE_TARGET is wrong:\n${_out}")
endif()
_run("the first build" "${CMAKE_COMMAND}" --build "${_work}/plain" --config Release)
file(GLOB_RECURSE _header "${_work}/plain/gauge.protocol.json.hpp")
list(LENGTH _header _count)
if(NOT _count EQUAL 1)
    message(FATAL_ERROR "the generated header is not in the build tree of 'plain'")
endif()
list(GET _header 0 _header)
file(TIMESTAMP "${_header}" _stamp_first "%s")
_text_of("${_header}" _generated)
if(NOT _generated MATCHES "^// Generated by lumex_protocol_gen.py from gauge.protocol.json: do not edit.")
    message(FATAL_ERROR "the banner of the header is wrong:\n${_generated}")
endif()
if(_generated MATCHES "${_work}")
    message(FATAL_ERROR "the header names a path of the build machine")
endif()
_run_consumer(plain)
execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1.1)
_run("the second build" "${CMAKE_COMMAND}" --build "${_work}/plain" --config Release)
file(TIMESTAMP "${_header}" _stamp_second "%s")
if(NOT _stamp_first STREQUAL _stamp_second)
    message(FATAL_ERROR "a build without a change wrote the header again")
endif()

# 2. An edited description writes the header again, and the program compiles.
execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1.1)
_replace_in("${_description}" "Read the water level" "Read the water level now")
_run("the build after an edit" "${CMAKE_COMMAND}" --build "${_work}/plain"
    --config Release)
_text_of("${_header}" _generated)
if(NOT _generated MATCHES "Read the water level now")
    message(FATAL_ERROR "the edit of the description did not reach the header")
endif()
file(TIMESTAMP "${_header}" _stamp_third "%s")
if(_stamp_third STREQUAL _stamp_first)
    message(FATAL_ERROR "the header was not written after an edit")
endif()
_run_consumer(plain)

# 3. A broken description fails the build with a line a compiler could print.
_replace_in("${_description}" "\"retries\": 2" "\"retry\": 2")
_run("the build of a broken description" EXPECT_FAIL
    "gauge\\.protocol\\.json:[0-9]+:[0-9]+: error: rows\\[0\\]\\.options: unknown member 'retry' \\(did you mean 'retries'\\?\\)"
    "${CMAKE_COMMAND}" --build "${_work}/plain" --config Release)
_replace_in("${_description}" "\"retry\": 2" "\"retries\": 2")
_run("the build after the repair" "${CMAKE_COMMAND}" --build "${_work}/plain"
    --config Release)

# 4. CHECK_IN: the header is in the source tree and the build only checks it.
set(_kept "${_work}/kept")
file(MAKE_DIRECTORY "${_kept}")
set(_kept_header "${_kept}/gauge.protocol.json.hpp")
_consume(checked "${_description}" "${_kept_header}")
if(NOT _out MATCHES "lumex_protocol update target: lumex_protocol_${_id}_update\n")
    message(FATAL_ERROR "UPDATE_TARGET is not the documented name:\n${_out}")
endif()
_run("the build without the header" EXPECT_FAIL "is missing for the description"
    "${CMAKE_COMMAND}" --build "${_work}/checked" --config Release)
_run("the update target" "${CMAKE_COMMAND}" --build "${_work}/checked"
    --config Release --target lumex_protocol_${_id}_update)
if(NOT EXISTS "${_kept_header}")
    message(FATAL_ERROR "the update target wrote no header")
endif()
_run("the build with the header" "${CMAKE_COMMAND}" --build "${_work}/checked"
    --config Release)
_run_consumer(checked)
_replace_in("${_description}" "Read the water level now" "Read the water level again")
_run("the build with a stale header" EXPECT_FAIL "is not what the description"
    "${CMAKE_COMMAND}" --build "${_work}/checked" --config Release)

# 5. The names of the platform macros are known from the package too: a row
# called after one is refused by the generator, with the advice to keep it as
# the name (the list is read from include/ of the package).
_replace_in("${_description}" "\"id\": \"ZERO\"" "\"id\": \"DELETE\"")
_run("the build with a row named like a platform macro" EXPECT_FAIL
    "gauge\\.protocol\\.json:[0-9]+:[0-9]+: error: rows\\[1\\]\\.id: 'DELETE' is the name of a platform macro"
    "${CMAKE_COMMAND}" --build "${_work}/plain" --config Release)

# 6. A description that does not exist stops the configure.
_run("the configure without the description" EXPECT_FAIL "does not exist"
    "${CMAKE_COMMAND}" -S "${_source}" -B "${_work}/missing" ${_common}
    "-DDESCRIPTION=${_work}/description/none.protocol.json")

# 7. A PYTHON that does not exist stops the configure with the message of the
# function, not a failed build later.
_run("the configure with a PYTHON that does not exist" EXPECT_FAIL
    "lumex_protocol_generate: a Python 3\\.8 interpreter is needed to generate gauge\\.protocol\\.json\\.hpp from gauge\\.protocol\\.json \\(set Python3_EXECUTABLE, pass PYTHON, or keep the header in the source tree with CHECK_IN\\) \\(PYTHON '[^']*no_such_python' is not an interpreter that exists\\)"
    "${CMAKE_COMMAND}" -S "${_source}" -B "${_work}/nopython" ${_common}
    "-DDESCRIPTION=${_description}" "-DPYTHON=${_work}/no_such_python")

# 8. Two descriptions of one file name for one target are refused.
file(COPY "${_source}/gauge.protocol.json" DESTINATION "${_work}/other")
_run("the configure with two descriptions of one name" EXPECT_FAIL
    "lumex_protocol_generate: protocol_generate_consumer already has a description named gauge\\.protocol\\.json \\(the target lumex_protocol_${_id} exists\\)"
    "${CMAKE_COMMAND}" -S "${_source}" -B "${_work}/twice" ${_common}
    "-DDESCRIPTION=${_description}"
    "-DSECOND_DESCRIPTION=${_work}/other/gauge.protocol.json")

add_executable(install_protocol_generate_consumer main.cpp)
