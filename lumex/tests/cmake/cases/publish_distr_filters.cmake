# PublishDistr copies Lumex shared libs and drops Tests / Example artifacts.

string(RANDOM LENGTH 8 _tok)
# TEMP exists only on Windows; without the fallbacks the tree went to /.
if(NOT "$ENV{TEMP}" STREQUAL "")
    set(_scratch "$ENV{TEMP}")
elseif(NOT "$ENV{TMPDIR}" STREQUAL "")
    set(_scratch "$ENV{TMPDIR}")
else()
    set(_scratch "/tmp")
endif()
set(_root "${_scratch}/lumex_distr_${_tok}")
set(_bin "${_root}/bin")
set(_distr "${_root}/DistrRelease")
file(MAKE_DIRECTORY "${_bin}")

# PublishDistr globs the host's shared-library names: Lumex*.dll on Windows,
# libLumex*.so* elsewhere. Executables have no extension outside Windows.
if(CMAKE_HOST_WIN32)
    set(_kept LumexCore_utility.dll)
    set(_symbols LumexCore_utility.pdb)
    set(_dropped
        LumexFakeTests.dll
        LumexXmlExample1.dll
        LumexUtilityCxx11Tests.exe
        LumexXmlExample1.exe)
else()
    set(_kept libLumexCore_utility.so.2.0.4.1)
    set(_symbols "${_kept}.debug")
    set(_dropped
        libLumexFakeTests.so
        libLumexXmlExample1.so
        LumexUtilityCxx11Tests
        LumexXmlExample1)
endif()

foreach(_name IN LISTS _kept _symbols _dropped)
    file(WRITE "${_bin}/${_name}" "stub")
endforeach()

execute_process(
    COMMAND ${CMAKE_COMMAND}
        -Dbin_dir=${_bin}
        -Ddistr_dir=${_distr}
        -P "${LUMEX_SOURCE_DIR}/cmake/PublishDistr.cmake"
    RESULT_VARIABLE _rv
    OUTPUT_VARIABLE _out
    ERROR_VARIABLE _err
)
if(NOT _rv EQUAL 0)
    file(REMOVE_RECURSE "${_root}")
    message(FATAL_ERROR
        "PublishDistr.cmake failed (${_rv})\n${_out}${_err}")
endif()

if(NOT EXISTS "${_distr}/${_kept}" OR NOT EXISTS "${_distr}/${_symbols}")
    file(REMOVE_RECURSE "${_root}")
    message(FATAL_ERROR
        "PublishDistr did not copy ${_kept} and ${_symbols}\n${_out}${_err}")
endif()

foreach(_forbidden IN LISTS _dropped)
    if(EXISTS "${_distr}/${_forbidden}")
        file(REMOVE_RECURSE "${_root}")
        message(FATAL_ERROR
            "PublishDistr copied forbidden artifact ${_forbidden}")
    endif()
endforeach()

# With only symbols left, discard the report without invoking the writer.
file(REMOVE "${_bin}/${_kept}")
set(_report "${_distr}/LumexLib-build-info.json")
file(WRITE "${_report}" "{}")
execute_process(
    COMMAND "${CMAKE_COMMAND}"
        "-Dbin_dir=${_bin}" "-Ddistr_dir=${_distr}"
        "-Dsource_dir=${LUMEX_SOURCE_DIR}"
        "-Dbuild_info_utils_dir=${LUMEX_SOURCE_DIR}/CMakeRoutines/utils"
        "-Dbuild_info_binary_dir=${_root}"
        "-Dpython_exe=${CMAKE_COMMAND}"
        -P "${LUMEX_SOURCE_DIR}/cmake/PublishDistr.cmake"
    RESULT_VARIABLE _rv OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
if(NOT _rv EQUAL 0 OR EXISTS "${_report}" OR NOT EXISTS "${_distr}/${_kept}"
        OR _err MATCHES "LumexBuildInfo:")
    message(FATAL_ERROR "PublishDistr empty publication failed: ${_rv}\n${_out}${_err}")
endif()

file(REMOVE_RECURSE "${_root}")
