# cmake/LumexHidapi.cmake
#
# hidapi 0.15.0, vendored under 3rdparty/hidapi (provenance:
# 3rdparty/hidapi/VENDORED.md). lumex_setup_hidapi() creates the in-tree STATIC
# C target lumex_3rdparty_hidapi (alias lumex::3rdparty_hidapi, not exported):
# Windows backend on Windows, IOKit on Apple systems (portable, not verified),
# and on other systems the backend of LUMEX_HIDAPI_BACKEND: hidraw (default,
# needs libudev) or libusb (needs libusb-1.0). LUMEX_HIDAPI_DIR replaces the
# vendored tree with another hidapi 0.15.0 source tree. LumexLib never calls
# hid_exit (another library's hidapi copy may share the process).
#
# On Windows the target takes cmake/hidapi_sdk_compat.h as a forced include
# (/FI for cl.exe and clang-cl, -include otherwise): the vendored Windows
# backend needs PROPERTYKEY from <wtypes.h>, which a consumer's
# WIN32_LEAN_AND_MEAN takes off the windows.h path. The vendored tree itself
# stays unpatched.
#
# lumex_setup_hidapi is a macro: hidapi is C, the root project enables CXX
# only, and enable_language() must run in file scope, which a function body is
# not. Call it from file scope of a CMakeLists.txt.

get_filename_component(_LUMEX_HIDAPI_DEFAULT_DIR
    "${CMAKE_CURRENT_LIST_DIR}/../3rdparty/hidapi" ABSOLUTE)
# A global property, not a variable: the setup function may be called from a
# consumer's directory, which does not see this file's directory scope. The
# same holds for the forced-include shim of the Windows target below.
set_property(GLOBAL PROPERTY LUMEX_HIDAPI_DEFAULT_DIR "${_LUMEX_HIDAPI_DEFAULT_DIR}")
set_property(GLOBAL PROPERTY LUMEX_HIDAPI_SDK_COMPAT_H
    "${CMAKE_CURRENT_LIST_DIR}/hidapi_sdk_compat.h")
get_filename_component(_LUMEX_HIDAPI_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set_property(GLOBAL PROPERTY LUMEX_HIDAPI_ROOT_DIR "${_LUMEX_HIDAPI_ROOT_DIR}")

# <out_var> is TRUE when the calling directory belongs to LumexLib's own project
# (PROJECT_SOURCE_DIR is LumexLib's root): there lumex_configure_vendored_target
# gives the hidapi target its optimization level. A consumer project that calls
# lumex_setup_hidapi from its own directory (also one that lies inside the
# LumexLib checkout, like the fixtures of the tests) gets the target as it
# always did, with CMake's own level.
function(_lumex_hidapi_in_own_project out_var)
    get_property(_root GLOBAL PROPERTY LUMEX_HIDAPI_ROOT_DIR)
    get_filename_component(_project "${PROJECT_SOURCE_DIR}" ABSOLUTE)
    if("${_project}" STREQUAL "${_root}")
        set(${out_var} TRUE PARENT_SCOPE)
    else()
        set(${out_var} FALSE PARENT_SCOPE)
    endif()
endfunction()

macro(lumex_setup_hidapi)
    if(NOT TARGET lumex_3rdparty_hidapi)
        if(NOT CMAKE_C_COMPILER_LOADED)
            enable_language(C)
            # C comes with CMake's own level in CMAKE_C_FLAGS_<CONFIG>, after the
            # strip of the root CMakeLists.txt (which saw C++ only). In LumexLib's
            # own project take it away here, in the directory that makes the
            # target: lumex_configure_vendored_target gives the target its level.
            # Not in a consumer's project: nothing there would.
            _lumex_hidapi_in_own_project(_lumex_in_own_project)
            if(_lumex_in_own_project AND COMMAND strip_default_optimization_flags)
                strip_default_optimization_flags(LANGUAGES C)
            endif()
            unset(_lumex_in_own_project)
        endif()
        _lumex_setup_hidapi_target()
    endif()
endmacro()

function(_lumex_setup_hidapi_target)
    if(LUMEX_HIDAPI_DIR)
        get_filename_component(_dir "${LUMEX_HIDAPI_DIR}" ABSOLUTE)
    else()
        get_property(_dir GLOBAL PROPERTY LUMEX_HIDAPI_DEFAULT_DIR)
    endif()

    set(_header "${_dir}/hidapi/hidapi.h")
    lumex_third_party_read_define(_major "${_header}" HID_API_VERSION_MAJOR)
    lumex_third_party_read_define(_minor "${_header}" HID_API_VERSION_MINOR)
    lumex_third_party_read_define(_patch "${_header}" HID_API_VERSION_PATCH)
    if(NOT "${_major}.${_minor}.${_patch}" STREQUAL "0.15.0")
        message(FATAL_ERROR
            "LumexLib needs hidapi 0.15.0, ${_header} has "
            "${_major}.${_minor}.${_patch}. Another library in the same "
            "process may carry its own hidapi 0.15.0 copy, and both copies must "
            "match.")
    endif()

    set(_public_includes "${_dir}/hidapi")
    set(_link "")
    if(WIN32)
        # hid.c includes hidapi_descriptor_reconstruct.c itself (as upstream
        # builds it): compiling both defines its functions twice (LNK4006).
        set(_sources "${_dir}/windows/hid.c")
        list(APPEND _public_includes "${_dir}/windows")
        # HidD_* and CM_Get_* are resolved at link time by the Windows SDK
        # import libraries (upstream's CMake does not list them).
        set(_link setupapi hid cfgmgr32)
    elseif(APPLE)
        set(_sources "${_dir}/mac/hid.c")
        list(APPEND _public_includes "${_dir}/mac")
        set(_link "-framework IOKit" "-framework CoreFoundation" "-framework AppKit")
    elseif(LUMEX_HIDAPI_BACKEND STREQUAL "libusb")
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(LUMEX_LIBUSB REQUIRED IMPORTED_TARGET libusb-1.0)
        find_package(Threads REQUIRED)
        set(_sources "${_dir}/libusb/hid.c")
        list(APPEND _public_includes "${_dir}/libusb")
        # An installed tree names the system libraries, not the imported
        # targets of this configure run.
        set(_link "$<BUILD_INTERFACE:PkgConfig::LUMEX_LIBUSB>"
            "$<INSTALL_INTERFACE:usb-1.0>" Threads::Threads)
    elseif(LUMEX_HIDAPI_BACKEND STREQUAL "hidraw")
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(LUMEX_LIBUDEV IMPORTED_TARGET libudev)
        if(NOT LUMEX_LIBUDEV_FOUND)
            message(FATAL_ERROR
                "LumexLib: the hidraw backend of hidapi needs libudev "
                "(package libudev-dev on Debian and Astra Linux, "
                "systemd-devel on Fedora), or set LUMEX_HIDAPI_BACKEND=libusb.")
        endif()
        set(_sources "${_dir}/linux/hid.c")
        set(_link "$<BUILD_INTERFACE:PkgConfig::LUMEX_LIBUDEV>"
            "$<INSTALL_INTERFACE:udev>")
    else()
        message(FATAL_ERROR
            "LumexLib: LUMEX_HIDAPI_BACKEND must be hidraw or libusb, "
            "not '${LUMEX_HIDAPI_BACKEND}'")
    endif()

    add_library(lumex_3rdparty_hidapi STATIC ${_sources})
    add_library(lumex::3rdparty_hidapi ALIAS lumex_3rdparty_hidapi)
    # A forced include rather than a patch of the vendored tree, which stays
    # byte-identical to upstream: PROPERTYKEY is declared in <wtypes.h>, the
    # SDK's <propkeydef.h> carries only the macro that uses it, and windows.h
    # reaches <wtypes.h> through ole2.h, which a consumer's directory-wide
    # WIN32_LEAN_AND_MEAN removes. Without the shim the #else branch of
    # hidapi_cfgmgr32.h (taken without HIDAPI_USE_DDK) fails with C2054, C2085
    # and C2143, and windows/hid.c with C2065 for the three Bluetooth keys.
    # Pinned by cmake.consumer_third_party_hidapi, which defines
    # WIN32_LEAN_AND_MEAN as a consumer does.
    if(WIN32)
        get_property(_compat GLOBAL PROPERTY LUMEX_HIDAPI_SDK_COMPAT_H)
        if(MSVC)
            # No literal quotes: CMake quotes an argument only when the path
            # has a space, and ninja keeps backslashed quotes as part of the
            # file name (C1083).
            target_compile_options(lumex_3rdparty_hidapi PRIVATE
                "/FI${_compat}")
        else()
            target_compile_options(lumex_3rdparty_hidapi PRIVATE
                "-include" "${_compat}")
        endif()
    endif()
    # Hidden on ELF and Mach-O (the exports of hidapi.h are empty there): a
    # shared library that links this static library keeps its hid_* functions
    # to itself, so another copy of hidapi in the process (the one of a second
    # binary or of another library) never interposes with it.
    set_target_properties(lumex_3rdparty_hidapi PROPERTIES
        C_VISIBILITY_PRESET hidden)
    foreach(_inc IN LISTS _public_includes)
        target_include_directories(lumex_3rdparty_hidapi SYSTEM PUBLIC
            "$<BUILD_INTERFACE:${_inc}>")
    endforeach()
    target_include_directories(lumex_3rdparty_hidapi SYSTEM PUBLIC
        "$<INSTALL_INTERFACE:include/lumex/3rdparty/hidapi>")
    # What lumex_third_party_install copies with the static library (the
    # transport links it privately; its public headers never include
    # hidapi.h): the header and the BSD license LumexLib uses hidapi under.
    set_target_properties(lumex_3rdparty_hidapi PROPERTIES
        INTERFACE_LUMEX_3RDPARTY_INSTALL_DIRS
            "${_dir}/hidapi;include/lumex/3rdparty/hidapi")
    if(EXISTS "${_dir}/LICENSE-bsd.txt")
        set_target_properties(lumex_3rdparty_hidapi PROPERTIES
            INTERFACE_LUMEX_3RDPARTY_LICENSE
                "${_dir}/LICENSE-bsd.txt;include/lumex/3rdparty/hidapi")
    endif()
    target_link_libraries(lumex_3rdparty_hidapi PUBLIC ${_link})
    lumex_third_party_quiet_includes(lumex_3rdparty_hidapi)
    lumex_third_party_finish(lumex_3rdparty_hidapi)
endfunction()
