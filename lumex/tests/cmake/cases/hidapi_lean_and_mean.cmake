# The Windows backend of the vendored hidapi with WIN32_LEAN_AND_MEAN.
#
# A consumer that defines WIN32_LEAN_AND_MEAN for every target of its tree
# (add_compile_definitions does, PeakExpertWeb's does) hands it to
# lumex_3rdparty_hidapi as well. The Windows SDK declares PROPERTYKEY in
# <wtypes.h>, which windows.h reaches through ole2.h - and that macro removes
# the include. The #else branch of hidapi_cfgmgr32.h (the one taken without
# HIDAPI_USE_DDK) then stops at its three DEFINE_PROPERTYKEY keys and
# windows/hid.c at the keys it uses. cmake/LumexHidapi.cmake forces
# cmake/hidapi_sdk_compat.h (an include of <wtypes.h>) into the target instead
# of patching the vendored tree, and the consumer fixture third_party_hidapi
# defines the macro to keep the build on that path.
#
# Part 1 reads the sources: the shim, the forced include of both compiler
# families, the fixture's define. Part 2 compiles the real windows/hid.c with
# every MSVC-like compiler on PATH (cl.exe, clang-cl): without the shim it must
# fail where PROPERTYKEY is missing, with the shim it must compile; a GNU
# Windows compiler checks the -include branch. Run the suite from a developer
# shell: without such a compiler only part 1 runs.

# --- part 1: the sources ---------------------------------------------------
file(READ "${LUMEX_SOURCE_DIR}/cmake/hidapi_sdk_compat.h" _shim_text)
if(NOT _shim_text MATCHES "#include <wtypes\\.h>")
    message(FATAL_ERROR "cmake/hidapi_sdk_compat.h does not include <wtypes.h>")
endif()

set(_usd "$")
file(READ "${LUMEX_SOURCE_DIR}/cmake/LumexHidapi.cmake" _hidapi_text)
foreach(_needle
        "set_property(GLOBAL PROPERTY LUMEX_HIDAPI_SDK_COMPAT_H"
        "/FI${_usd}{_compat}"
        "\"-include\" \"${_usd}{_compat}\"")
    string(FIND "${_hidapi_text}" "${_needle}" _pos)
    if(_pos EQUAL -1)
        message(FATAL_ERROR
            "cmake/LumexHidapi.cmake does not force cmake/hidapi_sdk_compat.h in: ${_needle} is missing")
    endif()
endforeach()

file(READ "${LUMEX_SOURCE_DIR}/lumex/tests/cmake/consumer/third_party_hidapi/CMakeLists.txt"
    _fixture_text)
string(FIND "${_fixture_text}" "add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX)" _pos)
if(_pos EQUAL -1)
    message(FATAL_ERROR
        "the third_party_hidapi fixture does not define WIN32_LEAN_AND_MEAN, so nothing builds the backend on this path")
endif()

# --- part 2: the translation unit ------------------------------------------
if(NOT CMAKE_HOST_WIN32)
    message(STATUS "not a Windows host: only the sources were checked")
    return()
endif()

set(_hidapi_dir "${LUMEX_SOURCE_DIR}/3rdparty/hidapi")
set(_source "${_hidapi_dir}/windows/hid.c")
set(_shim "${LUMEX_SOURCE_DIR}/cmake/hidapi_sdk_compat.h")
if(NOT EXISTS "${_source}")
    message(FATAL_ERROR "the vendored Windows backend is missing: ${_source}")
endif()

set(_work "${CMAKE_BINARY_DIR}/hidapi_lean_and_mean")
file(MAKE_DIRECTORY "${_work}")

set(_kinds "")
set(_paths "")
find_program(_cl NAMES cl)
if(_cl)
    list(APPEND _kinds MSVC)
    list(APPEND _paths "${_cl}")
endif()
find_program(_clang_cl NAMES clang-cl)
if(_clang_cl)
    list(APPEND _kinds MSVC)
    list(APPEND _paths "${_clang_cl}")
endif()
find_program(_mingw NAMES x86_64-w64-mingw32-gcc)
if(_mingw)
    list(APPEND _kinds GNU)
    list(APPEND _paths "${_mingw}")
endif()
if(NOT _paths)
    message(STATUS
        "no cl.exe, clang-cl or MinGW gcc on PATH: only the sources were checked")
    return()
endif()

# <kind> is MSVC (cl.exe, clang-cl: /FI) or GNU (MinGW gcc: -include). The
# result is "<exit code>|<compiler output>".
function(_hidapi_compile out_var kind compiler name mode)
    set(_object "${_work}/${name}.obj")
    set(_shim_flags "")
    if(mode STREQUAL "WITH_SHIM")
        if(kind STREQUAL "MSVC")
            set(_shim_flags "/FI${_shim}")
        else()
            set(_shim_flags "-include" "${_shim}")
        endif()
    endif()
    if(kind STREQUAL "MSVC")
        execute_process(
            COMMAND "${compiler}" /nologo /c /DWIN32_LEAN_AND_MEAN /DNOMINMAX
                "/I${_hidapi_dir}/hidapi" "/I${_hidapi_dir}/windows"
                ${_shim_flags} "/Fo${_object}" "${_source}"
            RESULT_VARIABLE _rv
            OUTPUT_VARIABLE _out
            ERROR_VARIABLE _err)
    else()
        execute_process(
            COMMAND "${compiler}" -c -DWIN32_LEAN_AND_MEAN -DNOMINMAX
                "-I${_hidapi_dir}/hidapi" "-I${_hidapi_dir}/windows"
                ${_shim_flags} -o "${_object}" "${_source}"
            RESULT_VARIABLE _rv
            OUTPUT_VARIABLE _out
            ERROR_VARIABLE _err)
    endif()
    set(${out_var} "${_rv}|${_out}${_err}" PARENT_SCOPE)
endfunction()

list(LENGTH _paths _count)
math(EXPR _last "${_count} - 1")
foreach(_index RANGE ${_last})
    list(GET _kinds ${_index} _kind)
    list(GET _paths ${_index} _compiler)
    get_filename_component(_label "${_compiler}" NAME_WE)

    _hidapi_compile(_plain "${_kind}" "${_compiler}" "${_label}-plain" NO_SHIM)
    if(_plain MATCHES "^0\\|")
        message(FATAL_ERROR
            "${_label} compiles windows/hid.c with WIN32_LEAN_AND_MEAN and no shim, so this case proves nothing:\n${_plain}")
    endif()
    if(NOT _plain MATCHES "PROPERTYKEY|PKEY_DeviceInterface_Bluetooth")
        message(FATAL_ERROR
            "${_label} fails without the shim, but not on PROPERTYKEY:\n${_plain}")
    endif()

    _hidapi_compile(_shimmed "${_kind}" "${_compiler}" "${_label}-shim" WITH_SHIM)
    if(NOT _shimmed MATCHES "^0\\|")
        message(FATAL_ERROR
            "${_label} does not compile windows/hid.c with the shim of cmake/hidapi_sdk_compat.h:\n${_shimmed}")
    endif()
    message(STATUS
        "hidapi_lean_and_mean: ${_label} fails without the shim and compiles with it")
endforeach()
