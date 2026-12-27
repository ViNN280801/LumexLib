# Run by cmake.build_info_report (a tree with LUMEX_GENERATE_BUILD_INFO, shared
# LumexCore_utility and LumexCore_contracts, Python 3).
#
# cmake/LumexBuildInfo.cmake, as publish_distr and the install hook run it, on
# two libraries of this very tree: one LumexLib-build-info.json holds the
# common sections once (the report of CMakeRoutines' GenerateBuildInfo.py, not
# the CMake-native text it falls back to) and a "libraries" list with each
# library's target and binary; the SHA-256 of each is the one of the file, and
# the target carries the optimization level the library was built with. A
# second call leaves a current report alone (publish_distr runs on every
# build), and a newer library gets a new report.
#
# Required: PYTHON, LUMEX_SOURCE_DIR, BINARY_DIR (the build tree), WORK_DIR,
# LIBRARY, OTHER_LIBRARY (two library files), EXPECTED_LEVEL, EXPECTED_LTO.

foreach(_var PYTHON LUMEX_SOURCE_DIR BINARY_DIR WORK_DIR LIBRARY OTHER_LIBRARY EXPECTED_LEVEL EXPECTED_LTO)
    if(NOT DEFINED ${_var} OR "${${_var}}" STREQUAL "")
        message(FATAL_ERROR "build_info_report: ${_var} is required")
    endif()
endforeach()

include("${LUMEX_SOURCE_DIR}/cmake/LumexBuildInfo.cmake")

file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${WORK_DIR}/bin")
file(COPY "${LIBRARY}" "${OTHER_LIBRARY}" DESTINATION "${WORK_DIR}/bin")
file(GLOB _files "${WORK_DIR}/bin/*")
set(_report "${WORK_DIR}/LumexLib-build-info.json")

# The install glob can include separate debug files. Even a newer symbol
# file must leave the library set and the freshness of the report unchanged.
set(_symbols "${WORK_DIR}/bin/libLumexCore_utility.so.2.0.4.1.debug")
file(WRITE "${_symbols}" "separate debug symbols")
function(_write)
    lumex_write_build_info("${LUMEX_SOURCE_DIR}/CMakeRoutines/utils"
        "${LUMEX_SOURCE_DIR}" "${BINARY_DIR}" "${PYTHON}" "${_report}" ${_files} "${_symbols}")
endfunction()

_write()
if(NOT EXISTS "${_report}")
    message(FATAL_ERROR "build_info_report: ${_report} was not written")
endif()
file(READ "${_report}" _json)
string(JSON _generator ERROR_VARIABLE _err GET "${_json}" meta generator)
if(_err OR NOT _generator STREQUAL "GenerateBuildInfo.py")
    message(FATAL_ERROR "build_info_report: not the report of GenerateBuildInfo.py:\n${_json}")
endif()
function(_expect_summary level lto)
    file(READ "${_report}" _text)
    string(JSON _level GET "${_text}" optimization level)
    string(JSON _lto GET "${_text}" optimization lto_enabled)
    string(JSON _type TYPE "${_text}" optimization lto_enabled)
    if(NOT _level STREQUAL level OR NOT _lto STREQUAL lto OR NOT _type STREQUAL "STRING")
        message(FATAL_ERROR
            "build_info_report: expected '${level}' and LTO '${lto}', got '${_level}' and '${_lto}' (${_type})")
    endif()
endfunction()
_expect_summary("${EXPECTED_LEVEL}" "${EXPECTED_LTO}")
set(_options "LumexLib-build-info-options.txt")
file(READ "${BINARY_DIR}/${_options}" _settings)
if(NOT _settings STREQUAL "${EXPECTED_LEVEL}\n${EXPECTED_LTO}\n")
    message(FATAL_ERROR "build_info_report: stale optimization settings")
endif()
foreach(_common compiler cmake git platform tools)
    string(JSON _type ERROR_VARIABLE _err TYPE "${_json}" ${_common})
    if(_err OR NOT _type STREQUAL "OBJECT")
        message(FATAL_ERROR "build_info_report: no common section ${_common}")
    endif()
endforeach()
string(JSON _top ERROR_VARIABLE _err TYPE "${_json}" target)
if(NOT _err)
    message(FATAL_ERROR "build_info_report: a per-library section at the top level")
endif()
string(JSON _count ERROR_VARIABLE _err LENGTH "${_json}" libraries)
if(_err OR NOT _count EQUAL 2)
    message(FATAL_ERROR "build_info_report: ${_count} libraries listed, 2 expected:\n${_json}")
endif()
math(EXPR _last "${_count} - 1")
foreach(_i RANGE 0 ${_last})
    string(JSON _name GET "${_json}" libraries ${_i} target name)
    file(COPY "${BINARY_DIR}/${_name}-build-info-context.json" DESTINATION "${WORK_DIR}")
    string(JSON _path GET "${_json}" libraries ${_i} binary path)
    string(JSON _sha GET "${_json}" libraries ${_i} binary sha256)
    get_filename_component(_file_name "${_path}" NAME)
    if(NOT _file_name MATCHES "^(lib)?${_name}\\.")
        message(FATAL_ERROR "build_info_report: target ${_name} listed with ${_file_name}")
    endif()
    file(SHA256 "${_path}" _expected)
    if(NOT _sha STREQUAL _expected)
        message(FATAL_ERROR "build_info_report: SHA-256 ${_sha} listed, ${_expected} of ${_file_name}")
    endif()
    # The optimization level of the library's compile commands, read from its
    # flags and options (CMakeRoutines get_applied_optimization_levels): an
    # object of <configuration>: <flag>, the flag a real level (-O2, /Od, ...).
    string(JSON _applied_type ERROR_VARIABLE _err TYPE "${_json}" libraries ${_i} target optimization_applied)
    if(_err OR NOT _applied_type STREQUAL "OBJECT")
        message(FATAL_ERROR "build_info_report: ${_name} has no optimization_applied object:\n${_json}")
    endif()
    string(JSON _applied_count LENGTH "${_json}" libraries ${_i} target optimization_applied)
    if(_applied_count LESS 1)
        message(FATAL_ERROR "build_info_report: ${_name} reports no applied optimization level")
    endif()
    string(JSON _applied_config MEMBER "${_json}" libraries ${_i} target optimization_applied 0)
    string(JSON _applied_flag GET "${_json}" libraries ${_i} target optimization_applied "${_applied_config}")
    if(NOT _applied_flag MATCHES "^[-/]O[^?]+$")
        message(FATAL_ERROR "build_info_report: expected an unambiguous optimization flag for ${_name} in ${_applied_config}, got '${_applied_flag}'")
    endif()
endforeach()

# Current report: left alone.
file(TIMESTAMP "${_report}" _first "%Y%m%d%H%M%S" UTC)
execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 2)
file(TOUCH "${_symbols}")
_write()
file(TIMESTAMP "${_report}" _second "%Y%m%d%H%M%S" UTC)
if(NOT _first STREQUAL _second)
    message(FATAL_ERROR "build_info_report: a current report was written again")
endif()

# One newer library: a new report.
list(GET _files 0 _touched)
execute_process(COMMAND "${CMAKE_COMMAND}" -E touch "${_touched}")
_write()
file(TIMESTAMP "${_report}" _third "%Y%m%d%H%M%S" UTC)
if(_third STREQUAL _second)
    message(FATAL_ERROR "build_info_report: the report was not renewed after a relink")
endif()

# Changing the LTO request under Portable leaves the binaries untouched.
# Model the next configure in a copy so the build's own contexts stay intact.
if(EXPECTED_LTO)
    set(_next_lto OFF)
else()
    set(_next_lto ON)
endif()
file(GLOB _contexts "${WORK_DIR}/*-build-info-context.json")
foreach(_context IN LISTS _contexts)
    file(READ "${_context}" _text)
    string(JSON _text SET "${_text}" lto_enabled "\"${_next_lto}\"")
    file(WRITE "${_context}" "${_text}")
endforeach()
execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 2)
set(BINARY_DIR "${WORK_DIR}")
file(WRITE "${BINARY_DIR}/${_options}" "${EXPECTED_LEVEL}\n${_next_lto}\n")
_write()
_expect_summary("${EXPECTED_LEVEL}" "${_next_lto}")
# Membership changes independently of timestamps. Removing a file and
# replacing it with an equally old file must both invalidate the report.
set(_both "${_files}")
foreach(_one IN LISTS _both)
    set(_files "${_one}")
    _write()
    file(READ "${_report}" _text)
    string(JSON _count LENGTH "${_text}" libraries)
    string(JSON _path GET "${_text}" libraries 0 binary path)
    file(TO_CMAKE_PATH "${_path}" _path)
    if(NOT _count EQUAL 1 OR NOT _path STREQUAL _one)
        message(FATAL_ERROR "build_info_report: stale library list for ${_one}")
    endif()
endforeach()

set(_files "")
_write()
if(EXISTS "${_report}")
    message(FATAL_ERROR "build_info_report: stale report for empty input")
endif()

# The standalone writer also accepts unfiltered input. Check both positions
# of a numeric library version and reject extra filename extensions.
set(_elf "${WORK_DIR}/libLumexCore_utility.so.2.0.4.1")
set(_mach "${WORK_DIR}/libLumexCore_contracts.2.0.dylib")
file(WRITE "${_elf}" "first library")
file(WRITE "${_mach}" "second library")
file(WRITE "${_mach}.debug" "symbols")
file(WRITE "${WORK_DIR}/LumexCore_utility.dll.pdb" "symbols")
execute_process(COMMAND "${PYTHON}" "${LUMEX_SOURCE_DIR}/Scripts/ReleaseTools/write_lumex_build_info.py"
    --utils-dir "${LUMEX_SOURCE_DIR}/CMakeRoutines/utils" --source-dir "${LUMEX_SOURCE_DIR}"
    --binary-dir "${BINARY_DIR}" --output "${_report}"
    "${_elf}" "${_symbols}" "${_mach}" "${_mach}.debug" "${WORK_DIR}/LumexCore_utility.dll.pdb"
    RESULT_VARIABLE _rc ERROR_VARIABLE _err)
if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "build_info_report: standalone writer failed: ${_err}")
endif()
file(READ "${_report}" _text)
string(JSON _count LENGTH "${_text}" libraries)
string(JSON _first_path GET "${_text}" libraries 0 binary path)
string(JSON _second_path GET "${_text}" libraries 1 binary path)
file(TO_CMAKE_PATH "${_first_path}" _first_path)
file(TO_CMAKE_PATH "${_second_path}" _second_path)
if(NOT _count EQUAL 2 OR NOT _first_path STREQUAL _mach OR NOT _second_path STREQUAL _elf)
    message(FATAL_ERROR "build_info_report: expected only the two versioned libraries")
endif()

# Bad context data makes the writer fail after a previous success.
set(_files "${_both}")
_write()
_expect_summary("${EXPECTED_LEVEL}" "${_next_lto}")
list(GET _both 0 _untouched)
list(GET _contexts 0 _bad_context)
file(WRITE "${_bad_context}" "invalid JSON")
file(TOUCH "${BINARY_DIR}/${_options}")
_write()
if(EXISTS "${_report}" OR NOT EXISTS "${_untouched}" OR NOT EXISTS "${_bad_context}")
    message(FATAL_ERROR "build_info_report: failed generation must discard only the report")
endif()
message(STATUS "build_info_report: renewed on relink, option or library change")
