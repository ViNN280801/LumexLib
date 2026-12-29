# The Windows backend of the vendored hidapi with WIN32_LEAN_AND_MEAN.
#
# A consumer that defines WIN32_LEAN_AND_MEAN for every target of its tree
# (add_compile_definitions does) hands it to lumex_3rdparty_hidapi as well, and
# with hidapi 0.15.0 the Windows backend then stopped: windows.h reaches
# <wtypes.h> and <winioctl.h> only without that macro, so PROPERTYKEY of the
# three DEFINE_PROPERTYKEY keys and the CTL_CODE family of the IOCTL_HID_*
# macros went missing. hidapi 0.16.0 undefines the macro at the top of
# windows/hid.c, so the vendored tree needs no forced include and no patch.
#
# Part 1 reads the sources: the vendored version, the undef, the wiring without
# a forced include, the fixture's define. Part 2 compiles the real windows/hid.c
# with the macro, with and without HIDAPI_USE_DDK - it must build - and the same
# translation unit with the undef removed - it must fail on PROPERTYKEY, so the
# case keeps catching a regression when the tree moves again. Run the suite from
# a developer shell: without a compiler only part 1 runs.

# --- part 1: the sources ---------------------------------------------------
file(READ "${LUMEX_SOURCE_DIR}/3rdparty/library/hidapi/hidapi/hidapi.h" _header_text)
if(NOT _header_text MATCHES "HID_API_VERSION_MINOR[ \t]+16")
    message(FATAL_ERROR
        "3rdparty/library/hidapi is not hidapi 0.16.0: hidapi.h has no HID_API_VERSION_MINOR 16")
endif()

file(READ "${LUMEX_SOURCE_DIR}/3rdparty/library/hidapi/windows/hid.c" _hid_c_text)
string(FIND "${_hid_c_text}" "#undef WIN32_LEAN_AND_MEAN" _pos_undef)
if(_pos_undef EQUAL -1)
    message(FATAL_ERROR
        "3rdparty/library/hidapi/windows/hid.c has no #undef WIN32_LEAN_AND_MEAN guard any more")
endif()

file(READ "${LUMEX_SOURCE_DIR}/cmake/LumexHidapi.cmake" _hidapi_text)
string(FIND "${_hidapi_text}" "/FI" _pos_fi)
if(NOT _pos_fi EQUAL -1)
    message(FATAL_ERROR
        "cmake/LumexHidapi.cmake forces an include into the hidapi target again; hidapi 0.16.0 needs none")
endif()
string(FIND "${_hidapi_text}" "\"-include\"" _pos_include)
if(NOT _pos_include EQUAL -1)
    message(FATAL_ERROR
        "cmake/LumexHidapi.cmake still passes -include to the hidapi target; hidapi 0.16.0 needs none")
endif()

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

set(_hidapi_dir "${LUMEX_SOURCE_DIR}/3rdparty/library/hidapi")
set(_work "${CMAKE_BINARY_DIR}/hidapi_lean_and_mean")
file(MAKE_DIRECTORY "${_work}")

# A copy of windows/ with the undef neutralized: the negative control. The
# guard around it stays, an empty body keeps the undef from happening.
set(_stripped "${_work}/no-undef")
file(REMOVE_RECURSE "${_stripped}")
file(COPY "${_hidapi_dir}/windows" DESTINATION "${_stripped}")
file(READ "${_stripped}/windows/hid.c" _hid_c_copy)
string(REPLACE "#undef WIN32_LEAN_AND_MEAN"
    "/* undef removed by cmake.hidapi_lean_and_mean */" _hid_c_copy "${_hid_c_copy}")
file(WRITE "${_stripped}/windows/hid.c" "${_hid_c_copy}")
if(_hid_c_copy MATCHES "#undef WIN32_LEAN_AND_MEAN")
    message(FATAL_ERROR "could not neutralize the undef in the copy, the negative control is void")
endif()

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

# <kind> is MSVC (cl.exe, clang-cl) or GNU (MinGW gcc). <source_root> is the
# tree whose windows/hid.c is compiled; the headers come from the vendored tree.
# The result is "<exit code>|<compiler output>".
function(_hidapi_compile out_var kind compiler name source_root extra_defines)
    set(_object "${_work}/${name}.obj")
    set(_defs "")
    foreach(_define IN LISTS extra_defines)
        if(_define STREQUAL "")
            continue()
        endif()
        if(kind STREQUAL "MSVC")
            list(APPEND _defs "/D${_define}")
        else()
            list(APPEND _defs "-D${_define}")
        endif()
    endforeach()
    if(kind STREQUAL "MSVC")
        execute_process(
            COMMAND "${compiler}" /nologo /c /DWIN32_LEAN_AND_MEAN /DNOMINMAX
                ${_defs}
                "/I${_hidapi_dir}/hidapi" "/I${source_root}/windows"
                "/Fo${_object}" "${source_root}/windows/hid.c"
            RESULT_VARIABLE _rv
            OUTPUT_VARIABLE _out
            ERROR_VARIABLE _err)
    else()
        execute_process(
            COMMAND "${compiler}" -c -DWIN32_LEAN_AND_MEAN -DNOMINMAX
                ${_defs}
                "-I${_hidapi_dir}/hidapi" "-I${source_root}/windows"
                -o "${_object}" "${source_root}/windows/hid.c"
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

    _hidapi_compile(_plain "${_kind}" "${_compiler}" "${_label}-plain"
        "${_hidapi_dir}" "")
    if(NOT _plain MATCHES "^0\\|")
        message(FATAL_ERROR
            "${_label} does not compile windows/hid.c with WIN32_LEAN_AND_MEAN, which hidapi 0.16.0 supports:\n${_plain}")
    endif()

    _hidapi_compile(_ddk "${_kind}" "${_compiler}" "${_label}-ddk"
        "${_hidapi_dir}" "HIDAPI_USE_DDK")
    if(NOT _ddk MATCHES "^0\\|")
        message(FATAL_ERROR
            "${_label} does not compile the HIDAPI_USE_DDK branch with WIN32_LEAN_AND_MEAN:\n${_ddk}")
    endif()

    _hidapi_compile(_noundef "${_kind}" "${_compiler}" "${_label}-noundef"
        "${_stripped}" "")
    if(_noundef MATCHES "^0\\|")
        message(FATAL_ERROR
            "${_label} compiles the copy without the undef, so this case no longer catches the 0.15.0 failure:\n${_noundef}")
    endif()
    if(NOT _noundef MATCHES "PROPERTYKEY|PKEY_DeviceInterface_Bluetooth")
        message(FATAL_ERROR
            "${_label} fails without the undef, but not on PROPERTYKEY:\n${_noundef}")
    endif()

    message(STATUS
        "hidapi_lean_and_mean: ${_label} builds both branches with the macro and fails without the undef")
endforeach()
