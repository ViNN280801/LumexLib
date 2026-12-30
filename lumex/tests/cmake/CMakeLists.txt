# lumex/tests/cmake/CMakeLists.txt
#
# Tests the CMake option helpers and keeps subdirectory wiring from
# drifting off cmake/LumexOptions.cmake. These are cmake -P scripts,
# not GoogleTest binaries. They register as CTest names cmake.<case> (the
# prefix of this directory, lumex_test_name) and run with the rest of the
# suite when LUMEX_BUILD_TESTS=ON.

# This directory is added before lumex/tests includes LumexGoogleTest.cmake.
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/LumexTestNames.cmake")

set(_LUMEX_CMAKE_RUN "${CMAKE_CURRENT_SOURCE_DIR}/run_one.cmake")

function(lumex_add_cmake_test name)
    lumex_test_name(_ctest_name ${name})
    add_test(NAME ${_ctest_name}
        COMMAND ${CMAKE_COMMAND}
            -DCASE=${name}
            -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
            -P ${_LUMEX_CMAKE_RUN}
    )
    set_tests_properties(${_ctest_name} PROPERTIES
        LABELS "cmake"
        TIMEOUT 30
    )
endfunction()

function(lumex_add_cmake_fail_test name pattern)
    lumex_test_name(_ctest_name ${name})
    add_test(NAME ${_ctest_name}
        COMMAND ${CMAKE_COMMAND}
            -DCASE=${name}
            -DCASE_EXPECT_FAIL=1
            -DCASE_FAIL_PATTERN=${pattern}
            -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
            -P ${_LUMEX_CMAKE_RUN}
    )
    set_tests_properties(${_ctest_name} PROPERTIES
        LABELS "cmake"
        TIMEOUT 30
    )
endfunction()

lumex_add_cmake_test(options_declared)
lumex_add_cmake_test(effective_flags)
lumex_add_cmake_test(effective_matrix)
lumex_add_cmake_test(effective_group_off_keeps_module_var)
lumex_add_cmake_test(double_include_modules)
lumex_add_cmake_test(require_graph_all_edges)
lumex_add_cmake_test(require_ok)
lumex_add_cmake_test(require_ok_applied_off)
lumex_add_cmake_test(require_ok_xml_off)
lumex_add_cmake_test(require_ok_xml_on_applied_off)
lumex_add_cmake_test(require_ok_all_groups_off)
lumex_add_cmake_test(require_ok_independents_off)
lumex_add_cmake_test(require_ok_protocol_without_framing)
lumex_add_cmake_test(require_ok_math_off_utility_off)
lumex_add_cmake_test(require_ok_time_off_without_time_consumers)
lumex_add_cmake_test(require_ok_string_off_without_string_consumers)
lumex_add_cmake_test(require_ok_filesystem_off_without_fs_consumers)
lumex_add_cmake_test(require_ok_only_math)
lumex_add_cmake_test(require_ok_smart_ptr_without_utility)
lumex_add_cmake_test(require_ok_only_utility_and_math)
lumex_add_cmake_test(require_ok_logger_without_core)
lumex_add_cmake_test(require_ok_logger_and_circular_buffer_without_core)
lumex_add_cmake_test(require_ok_logger_ini)
lumex_add_cmake_test(require_ok_logger_xml)
lumex_add_cmake_test(require_ok_contracts_semantics)
lumex_add_cmake_test(wiring_subdirs)
lumex_add_cmake_test(wiring_distr)
lumex_add_cmake_test(wiring_install_umbrellas)
lumex_add_cmake_test(wiring_third_party_layout)
lumex_add_cmake_test(wiring_license_install)
lumex_add_cmake_test(license_collection)
lumex_add_cmake_test(wiring_transport_udev_install)
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    lumex_add_cmake_test(transport_udev_verify)
    lumex_test_name(_ctest_name transport_udev_verify)
    set_tests_properties(${_ctest_name} PROPERTIES
        SKIP_REGULAR_EXPRESSION "LUMEX_UDEV_SKIP")
endif()
lumex_add_cmake_test(wiring_transport_framing)
lumex_add_cmake_test(wiring_transport_protocol)
lumex_add_cmake_test(wiring_transport_hid)
lumex_add_cmake_test(require_ok_transport_without_framing)
lumex_add_cmake_test(publish_distr_filters)
lumex_add_cmake_test(cpack_nsis)
lumex_add_cmake_test(dev_artifacts)
lumex_add_cmake_test(install_bin_runtime)
lumex_add_cmake_test(release_tag_build)
lumex_add_cmake_test(wiring_field_reflection)
lumex_add_cmake_test(wiring_field_reflection_no_leak)
lumex_add_cmake_test(wiring_sanitizers)
lumex_add_cmake_test(options_field_reflection_and_nlohmann)
lumex_add_cmake_test(sanitizer_asan_release_warns)
lumex_add_cmake_test(sanitizer_ubsan_release_warns)
lumex_add_cmake_test(sanitizer_tsan_release_warns)
lumex_add_cmake_test(sanitizer_asan_minsizerel_warns)
lumex_add_cmake_test(sanitizer_ubsan_minsizerel_warns)
lumex_add_cmake_test(sanitizer_tsan_minsizerel_warns)
lumex_add_cmake_test(sanitizer_any_release_warns)
lumex_add_cmake_test(sanitizer_debug_silent)
lumex_add_cmake_test(sanitizer_relwithdebinfo_silent)
lumex_add_cmake_test(sanitizer_off_release_silent)
lumex_add_cmake_test(sanitizer_off_minsizerel_silent)
lumex_add_cmake_test(sanitizer_multiconfig_release_warns)
lumex_add_cmake_test(sanitizer_multiconfig_minsizerel_warns)
lumex_add_cmake_test(sanitizer_multiconfig_debug_only_silent)
lumex_add_cmake_test(wiring_build_info)
lumex_add_cmake_test(wiring_msvc_vcvars)
lumex_add_cmake_test(wiring_version_config)
lumex_add_cmake_test(wiring_static_analysis)
lumex_add_cmake_test(wiring_max_standard_compliance)
lumex_add_cmake_test(wiring_werror)
lumex_add_cmake_test(wiring_install_dirs_order)
lumex_add_cmake_test(wiring_install_share_layout)
lumex_add_cmake_test(wiring_protocol_generate)
lumex_add_cmake_test(wiring_examples_standalone)
lumex_add_cmake_test(wiring_package_config_target_order)
lumex_add_cmake_test(wiring_benchmark_std23_guard)
lumex_add_cmake_test(lint_msvc_pragmas_script)
lumex_add_cmake_test(lint_std_header_guards_script)
lumex_add_cmake_test(lint_no_typedef_script)
lumex_add_cmake_test(lint_constexpr_special_members_script)
lumex_add_cmake_test(wiring_package_config_modules)
lumex_add_cmake_test(lint_headers_standalone_script)
lumex_add_cmake_test(release_diagnostics_script)
lumex_add_cmake_test(release_script_options)
lumex_add_cmake_test(release_script_dry_run)
lumex_add_cmake_test(compile_script_cmake_args)
lumex_add_cmake_test(wiring_build_timing)
lumex_add_cmake_test(wiring_generate_build_info)
lumex_add_cmake_test(configure_build_info_python)
lumex_add_cmake_test(hid_default_decision)
# The vendored hidapi Windows backend under a consumer's WIN32_LEAN_AND_MEAN:
# cmake/LumexHidapi.cmake forces cmake/hidapi_sdk_compat.h in, the fixture
# third_party_hidapi defines the macro. The case compiles the real
# windows/hid.c with every compiler on PATH, so it gets more time than the pure
# source cases.
lumex_add_cmake_test(hidapi_lean_and_mean)
lumex_test_name(_lumex_hidapi_lean_and_mean hidapi_lean_and_mean)
set_tests_properties(${_lumex_hidapi_lean_and_mean} PROPERTIES TIMEOUT 300)
lumex_add_cmake_test(wiring_warning_suppression)
lumex_add_cmake_test(wiring_recursive_source_collection)
lumex_add_cmake_test(wiring_compile_commands)
lumex_add_cmake_test(wiring_export_namespace)
lumex_add_cmake_test(wiring_rc_windows_only)
lumex_add_cmake_test(wiring_posix_system_libraries)
lumex_add_cmake_test(source_no_inline_variable_in_cpp)
lumex_add_cmake_test(source_no_public_api_inline_in_cpp)
lumex_add_cmake_test(source_no_public_api_inline_declaration)
lumex_add_cmake_test(source_seh_translator_branches)
lumex_add_cmake_test(source_function_name_by_compiler)
lumex_add_cmake_test(source_crc_spec_storage_complete)
lumex_add_cmake_test(source_enumeration_uses_bounded_open)
lumex_add_cmake_test(wiring_xml_no_keep_flags)
lumex_add_cmake_test(wiring_xml_no_wchar_mode)
lumex_add_cmake_test(source_std_array_included)
lumex_add_cmake_test(source_xml_examples_own_files)
lumex_add_cmake_test(wiring_gtest_cxx_stdlib)
lumex_add_cmake_test(wiring_gtest_asan_use_after_return)
lumex_add_cmake_test(wiring_embedding)
lumex_add_cmake_test(wiring_include_order_ctest)
lumex_add_cmake_test(wiring_headers_standalone_ctest)
lumex_add_cmake_test(wiring_clang_stdlib)
lumex_add_cmake_test(wiring_toolchain_rpath)
lumex_add_cmake_test(asan_clang_cl_runtime_library)
lumex_add_cmake_test(gtest_discovery_does_not_lock_exe)
lumex_add_cmake_test(wiring_atomic)
lumex_add_cmake_test(wiring_math_constants)
lumex_add_cmake_test(wiring_dwcas)
lumex_add_cmake_test(wiring_ordering)
lumex_add_cmake_test(wiring_span)
lumex_add_cmake_test(wiring_string_view)
lumex_add_cmake_test(wiring_string_view_export)
lumex_add_cmake_test(wiring_unicode_users)
lumex_add_cmake_test(wiring_units)
lumex_add_cmake_test(wiring_consumer_off_lists)
lumex_add_cmake_test(wiring_hazard_pointer)
lumex_add_cmake_test(wiring_hazard_pointer_export)
lumex_add_cmake_test(wiring_contracts)
lumex_add_cmake_test(wiring_contracts_export)
lumex_add_cmake_test(wiring_smart_ptr)
lumex_add_cmake_test(wiring_atomic_smart_ptr_edge)
lumex_add_cmake_test(wiring_optional)
lumex_add_cmake_test(wiring_test_names)
lumex_add_cmake_test(wiring_standard_suites)
lumex_add_cmake_test(wiring_exception_crash_lock)
lumex_add_cmake_test(wiring_expected_global_names)
lumex_add_cmake_test(wiring_path_compile_checks)

# configure_msvc_vcvars is a no-op on non-Windows hosts, so the guard against
# calling it after project() can only fire on Windows.
if(CMAKE_HOST_WIN32)
    lumex_add_cmake_fail_test(wiring_msvc_vcvars_after_project
        "must be called BEFORE project")
endif()

lumex_add_cmake_fail_test(wiring_test_names_outside_root
    "the directory is not under the root")
lumex_add_cmake_fail_test(require_fail_base64_without_utility
    "LUMEX_BUILD_BASE64 is enabled but requires LUMEX_BUILD_UTILITY")
lumex_add_cmake_fail_test(require_fail_crc_without_utility
    "LUMEX_BUILD_CRC is enabled but requires LUMEX_BUILD_UTILITY")
lumex_add_cmake_fail_test(require_fail_framing_without_crc
    "LUMEX_BUILD_FRAMING is enabled but requires LUMEX_BUILD_CRC")
lumex_add_cmake_fail_test(require_fail_framing_without_contracts
    "LUMEX_BUILD_FRAMING is enabled but requires LUMEX_BUILD_CONTRACTS")
lumex_add_cmake_fail_test(require_fail_framing_without_expected
    "LUMEX_BUILD_FRAMING is enabled but requires LUMEX_BUILD_EXPECTED")
lumex_add_cmake_fail_test(require_fail_interprocess_without_expected
    "LUMEX_BUILD_INTERPROCESS is enabled but requires LUMEX_BUILD_EXPECTED")
lumex_add_cmake_fail_test(require_fail_interprocess_without_filesystem
    "LUMEX_BUILD_INTERPROCESS is enabled but requires LUMEX_BUILD_FILESYSTEM")
lumex_add_cmake_fail_test(require_fail_interprocess_without_reflection
    "LUMEX_BUILD_INTERPROCESS is enabled but requires LUMEX_BUILD_REFLECTION")
lumex_add_cmake_fail_test(require_fail_protocol_without_reflection
    "LUMEX_BUILD_PROTOCOL is enabled but requires LUMEX_BUILD_REFLECTION")
lumex_add_cmake_fail_test(require_fail_protocol_without_string_view
    "LUMEX_BUILD_PROTOCOL is enabled but requires LUMEX_BUILD_STRING_VIEW")
lumex_add_cmake_fail_test(require_fail_transport_without_serial
    "LUMEX_BUILD_TRANSPORT is enabled but requires LUMEX_BUILD_SERIAL")
# base64, crc, exceptions and xml link the string_view module (the views their
# string overloads take below C++17). Each case switches the modules checked
# before it off, so that the module under test is the one that fails.
lumex_add_cmake_fail_test(require_fail_base64_without_string_view
    "LUMEX_BUILD_BASE64 is enabled but requires LUMEX_BUILD_STRING_VIEW")
lumex_add_cmake_fail_test(require_fail_crc_without_string_view
    "LUMEX_BUILD_CRC is enabled but requires LUMEX_BUILD_STRING_VIEW")
lumex_add_cmake_fail_test(require_fail_xml_without_string_view
    "LUMEX_BUILD_XML is enabled but requires LUMEX_BUILD_STRING_VIEW")
lumex_add_cmake_fail_test(require_fail_exceptions_without_string_view
    "LUMEX_BUILD_EXCEPTIONS is enabled but requires LUMEX_BUILD_STRING_VIEW")
# base64 and crc link the span module too, but utility requires it as well and
# is checked first, so only that edge can be tested alone
# (cmake.wiring_span pins the other two).
lumex_add_cmake_fail_test(require_fail_utility_without_span
    "LUMEX_BUILD_UTILITY is enabled but requires LUMEX_BUILD_SPAN")
lumex_add_cmake_fail_test(require_fail_utility_without_optional
    "LUMEX_BUILD_UTILITY is enabled but requires LUMEX_BUILD_OPTIONAL")
# math returns the library optional; utility is switched off in the case, so
# the edge under test is math -> optional.
lumex_add_cmake_fail_test(require_fail_math_without_optional
    "LUMEX_BUILD_MATH is enabled but requires LUMEX_BUILD_OPTIONAL")
lumex_add_cmake_fail_test(require_fail_environment_without_utility
    "LUMEX_BUILD_ENVIRONMENT is enabled but requires LUMEX_BUILD_UTILITY")
lumex_add_cmake_fail_test(require_fail_filesystem_without_utility
    "LUMEX_BUILD_FILESYSTEM is enabled but requires LUMEX_BUILD_UTILITY")
lumex_add_cmake_fail_test(require_fail_fmt_without_utility
    "LUMEX_BUILD_FMT is enabled but requires LUMEX_BUILD_UTILITY")
lumex_add_cmake_fail_test(require_fail_reflection_without_utility
    "LUMEX_BUILD_REFLECTION is enabled but requires LUMEX_BUILD_UTILITY")
lumex_add_cmake_fail_test(require_fail_utility_without_math
    "LUMEX_BUILD_UTILITY is enabled but requires LUMEX_BUILD_MATH")
# hazard_pointer links utility and span; utility requires span itself and is
# checked first, so only the utility edge can fail alone (cmake.wiring_hazard_pointer
# pins the other).
lumex_add_cmake_fail_test(require_fail_hazard_pointer_without_utility
    "LUMEX_BUILD_HAZARD_POINTER is enabled but requires LUMEX_BUILD_UTILITY")
lumex_add_cmake_fail_test(require_fail_contracts_without_utility
    "LUMEX_BUILD_CONTRACTS is enabled but requires LUMEX_BUILD_UTILITY")
lumex_add_cmake_fail_test(require_fail_contracts_invalid_semantic
    "Invalid LUMEX_CONTRACTS_SEMANTIC='FAST'")
lumex_add_cmake_fail_test(require_fail_serial_without_core
    "LUMEX_BUILD_SERIAL is enabled but requires LUMEX_BUILD_UTILITY")
lumex_add_cmake_fail_test(require_fail_xml_without_core
    "LUMEX_BUILD_XML is enabled but requires LUMEX_BUILD_UTILITY")
lumex_add_cmake_fail_test(require_fail_xml_without_utility
    "LUMEX_BUILD_XML is enabled but requires LUMEX_BUILD_UTILITY")
lumex_add_cmake_fail_test(require_fail_xml_without_unicode
    "LUMEX_BUILD_XML is enabled but requires LUMEX_BUILD_UNICODE")
lumex_add_cmake_fail_test(require_fail_unicode_without_utility
    "LUMEX_BUILD_UNICODE is enabled but requires LUMEX_BUILD_UTILITY")
# units links expected, math, string_view and utility; its edges are checked
# last, so each case switches off the module it tests and every module that
# is checked before units and requires that module.
lumex_add_cmake_fail_test(require_fail_units_without_expected
    "LUMEX_BUILD_UNITS is enabled but requires LUMEX_BUILD_EXPECTED")
lumex_add_cmake_fail_test(require_fail_units_without_string_view
    "LUMEX_BUILD_UNITS is enabled but requires LUMEX_BUILD_STRING_VIEW")
# filesystem, serial, hardware and resource_monitor link unicode (their sources
# convert wchar_t text with to_utf8 / to_wide). Each case switches off the
# modules checked before it (xml, then the other three in the order of
# cmake/LumexModules.cmake), so that the module under test is the one that fails.
lumex_add_cmake_fail_test(require_fail_hardware_without_unicode
    "LUMEX_BUILD_HARDWARE is enabled but requires LUMEX_BUILD_UNICODE")
lumex_add_cmake_fail_test(require_fail_resource_monitor_without_unicode
    "LUMEX_BUILD_RESOURCE_MONITOR is enabled but requires LUMEX_BUILD_UNICODE")
lumex_add_cmake_fail_test(require_fail_serial_without_unicode
    "LUMEX_BUILD_SERIAL is enabled but requires LUMEX_BUILD_UNICODE")
lumex_add_cmake_fail_test(require_fail_filesystem_without_unicode
    "LUMEX_BUILD_FILESYSTEM is enabled but requires LUMEX_BUILD_UNICODE")
lumex_add_cmake_fail_test(require_fail_core_off_xml_applied_off
    "LUMEX_BUILD_XML is enabled but requires LUMEX_BUILD_UTILITY")
lumex_add_cmake_fail_test(require_fail_time_without_environment
    "LUMEX_BUILD_TIME is enabled but requires LUMEX_BUILD_ENVIRONMENT")
lumex_add_cmake_fail_test(require_fail_temporary_without_environment
    "LUMEX_BUILD_TEMPORARY is enabled but requires LUMEX_BUILD_ENVIRONMENT")
lumex_add_cmake_fail_test(require_fail_temporary_without_filesystem
    "LUMEX_BUILD_TEMPORARY is enabled but requires LUMEX_BUILD_FILESYSTEM")
lumex_add_cmake_fail_test(require_fail_exceptions_without_time
    "LUMEX_BUILD_EXCEPTIONS is enabled but requires LUMEX_BUILD_TIME")
lumex_add_cmake_fail_test(require_fail_exceptions_without_string
    "LUMEX_BUILD_EXCEPTIONS is enabled but requires LUMEX_BUILD_STRING")
lumex_add_cmake_fail_test(require_fail_logging_without_filesystem
    "LUMEX_BUILD_LOGGING is enabled but requires LUMEX_BUILD_FILESYSTEM")
lumex_add_cmake_fail_test(require_fail_logging_without_string
    "LUMEX_BUILD_LOGGING is enabled but requires LUMEX_BUILD_STRING")
lumex_add_cmake_fail_test(require_fail_hardware_without_logging
    "LUMEX_BUILD_HARDWARE is enabled but requires LUMEX_BUILD_LOGGING")
lumex_add_cmake_fail_test(require_fail_resource_monitor_without_expected
    "LUMEX_BUILD_RESOURCE_MONITOR is enabled but requires LUMEX_BUILD_EXPECTED")
lumex_add_cmake_fail_test(require_fail_resource_monitor_without_logging
    "LUMEX_BUILD_RESOURCE_MONITOR is enabled but requires LUMEX_BUILD_LOGGING")
lumex_add_cmake_fail_test(require_fail_settings_without_logging
    "LUMEX_BUILD_SETTINGS is enabled but requires LUMEX_BUILD_LOGGING")
lumex_add_cmake_fail_test(require_fail_json_without_reflection
    "LUMEX_BUILD_JSON is enabled but requires LUMEX_BUILD_REFLECTION")
lumex_add_cmake_fail_test(require_fail_json_without_string_view
    "LUMEX_BUILD_JSON is enabled but requires LUMEX_BUILD_STRING_VIEW")
lumex_add_cmake_fail_test(require_fail_logger_ini_without_settings
    "LUMEX_LOGGER_CONFIG_FORMAT=INI requires LUMEX_BUILD_SETTINGS")
lumex_add_cmake_fail_test(require_fail_logger_xml_without_xml
    "LUMEX_LOGGER_CONFIG_FORMAT=XML requires LUMEX_BUILD_XML")
lumex_add_cmake_fail_test(require_fail_logger_invalid_format
    "Invalid LUMEX_LOGGER_CONFIG_FORMAT='TOML'")

# Consumer smoke: configure, build and run a tiny project that embeds
# LumexLib and includes the reflection umbrella with lumex::reflection alone
# (no nlohmann), once with LUMEX_WITH_FIELD_REFLECTION OFF and once ON. The
# nested build reuses this tree's generator and compiler and the calling
# shell's environment (MSVC: run ctest from a developer shell, otherwise the
# case is reported as skipped).
set(_LUMEX_CONSUMER_RUN "${CMAKE_CURRENT_SOURCE_DIR}/consumer/run_consumer.cmake")

if(UNIX)
    lumex_test_name(_ctest_name consumer_diagnostics)
    add_test(NAME ${_ctest_name}
        COMMAND ${CMAKE_COMMAND}
            "-DRUNNER=${_LUMEX_CONSUMER_RUN}"
            "-DGENERATOR=${CMAKE_GENERATOR}"
            "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer_diagnostics"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cases/consumer_diagnostics.cmake
    )
    set_tests_properties(${_ctest_name} PROPERTIES LABELS "cmake;consumer" TIMEOUT 60)
endif()

# A compiler outside the system paths keeps its C++ runtime (libstdc++ and
# libgcc_s, or libc++, libc++abi and libunwind) outside the loader's
# directories. The fixture's own executable is not configured by LumexBuild, so
# the nested build gets the directories as CMAKE_BUILD_RPATH; both libraries,
# because a fixture that links a Lumex library takes libc++ from it and one that
# links header-only modules keeps the compiler's default.
get_toolchain_runtime_directories(_LUMEX_CONSUMER_RPATH STDLIB libstdc++ libc++)

function(lumex_add_consumer_test name fixture)
    # The nested build uses this tree's C++ flags (a --gcc-toolchain, for
    # example) and its Clang standard library choice, so it builds like the
    # tree that runs it, and runs with the runtime of this tree's compiler.
    # The other arguments go to the fixture's configure, up to an optional
    # RUN_PREFIX <command...>, which is put before the fixture's executable.
    # BUILD_TYPE <type> (default Release) is the build type of the nested
    # build: a warning that shows only without inlining (cl.exe C4702 of a
    # conditional with a comma operand shows at /Od and /Ob0) needs Debug.
    cmake_parse_arguments(ARG "" "BUILD_TYPE" "RUN_PREFIX" ${ARGN})
    if(NOT ARG_BUILD_TYPE)
        set(ARG_BUILD_TYPE Release)
    endif()
    lumex_test_name(_ctest_name ${name})
    add_test(NAME ${_ctest_name}
        COMMAND ${CMAKE_COMMAND}
            -DCASE=${fixture}
            -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
            # /c/<name> and not consumer/<name>: the nested build of a
            # fixture embeds the whole library, and its deepest object path
            # must stay under MAX_PATH for cl.exe (see run_consumer.cmake).
            -DWORK_DIR=${CMAKE_BINARY_DIR}/c/${name}
            -DGENERATOR=${CMAKE_GENERATOR}
            -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
            "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
            -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
            "-DBUILD_RPATH=${_LUMEX_CONSUMER_RPATH}"
            -DBUILD_TYPE=${ARG_BUILD_TYPE}
            "-DEXTRA_ARGS=${ARG_UNPARSED_ARGUMENTS}"
            "-DRUN_PREFIX=${ARG_RUN_PREFIX}"
            -P ${_LUMEX_CONSUMER_RUN}
    )
    set_tests_properties(${_ctest_name} PROPERTIES
        LABELS "cmake;consumer"
        TIMEOUT 900
        SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
        RUN_SERIAL TRUE
    )
endfunction()

lumex_add_consumer_test(consumer_reflection_umbrella_field_reflection_off
    reflection_umbrella -DLUMEX_WITH_FIELD_REFLECTION=OFF)
lumex_add_consumer_test(consumer_reflection_umbrella_field_reflection_on
    reflection_umbrella -DLUMEX_WITH_FIELD_REFLECTION=ON)
# MSVC consumers that set no /Zc:__cplusplus must still see the real
# __cplusplus in Lumex headers (the INTERFACE flag of every module target).
lumex_add_consumer_test(consumer_cplusplus_macro cplusplus_macro)

# Third-party code of the transport layer (cmake/LumexAsio.cmake,
# cmake/LumexBoostContext.cmake, cmake/LumexHidapi.cmake): the vendored copies
# build and run, the version pins and the override hold, an existing consumer
# target is reused, a strict consumer sees no warning from them, and two copies
# coexist in one process the way LumexLib and another library may.
lumex_add_consumer_test(consumer_third_party_asio_cxx11 third_party_asio
    -DFIXTURE_CXX_STANDARD=11)
lumex_add_consumer_test(consumer_third_party_asio_cxx20 third_party_asio
    -DFIXTURE_CXX_STANDARD=20)
lumex_add_consumer_test(consumer_third_party_asio_override third_party_asio
    -DFIXTURE_CXX_STANDARD=11
    "-DLUMEX_ASIO_DIR=${LumexLib_SOURCE_DIR}/3rdparty/library/asio/include")
lumex_add_consumer_test(consumer_third_party_asio_wrong_version
    third_party_asio_wrong_version)
lumex_test_name(_lumex_wrong_asio consumer_third_party_asio_wrong_version)
set_tests_properties(${_lumex_wrong_asio} PROPERTIES
    PASS_REGULAR_EXPRESSION "LumexLib needs Asio 103600")
lumex_add_consumer_test(consumer_third_party_reuse third_party_reuse)
lumex_add_consumer_test(consumer_third_party_boost_context third_party_boost_context)
if(UNIX AND NOT APPLE)
    # The ucontext backend under AddressSanitizer (BOOST_USE_ASAN).
    lumex_add_consumer_test(consumer_third_party_boost_context_asan
        third_party_boost_context -DLUMEX_USE_ASAN=ON)
endif()
# Coroutines that migrate between threads: the plain build, and the ucontext
# backend under ThreadSanitizer (BOOST_USE_TSAN; a SEGV without it).
lumex_add_consumer_test(consumer_third_party_boost_context_threads
    third_party_boost_context_threads)
if(UNIX AND NOT APPLE)
    # A kernel with a wide address-space randomization (vm.mmap_rnd_bits > 28)
    # stops a ThreadSanitizer program at start ("unexpected memory mapping"):
    # run it with the layout fixed where setarch is there.
    find_program(_lumex_setarch setarch)
    set(_lumex_tsan_run_prefix "")
    if(_lumex_setarch)
        set(_lumex_tsan_run_prefix RUN_PREFIX "${_lumex_setarch}" "${CMAKE_HOST_SYSTEM_PROCESSOR}" -R)
    endif()
    lumex_add_consumer_test(consumer_third_party_boost_context_threads_tsan
        third_party_boost_context_threads -DLUMEX_USE_TSAN=ON
        ${_lumex_tsan_run_prefix})
endif()
lumex_add_consumer_test(consumer_third_party_hidapi third_party_hidapi)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    lumex_add_consumer_test(consumer_third_party_hidapi_libusb third_party_hidapi
        -DLUMEX_HIDAPI_BACKEND=libusb)
endif()
lumex_add_consumer_test(consumer_third_party_warnings third_party_warnings)
lumex_add_consumer_test(consumer_third_party_warnings_debug third_party_warnings
    BUILD_TYPE Debug)
# One exception-handling model per compile command of this tree (two make
# cl.exe print D9025 and the last one wins). compile_commands.json is written
# by the Ninja and Makefile generators of a top-level tree.
if(MSVC AND LUMEX_IS_TOP_LEVEL AND CMAKE_EXPORT_COMPILE_COMMANDS
   AND CMAKE_GENERATOR MATCHES "Ninja|Makefiles")
    lumex_test_name(_ctest_name single_eh_model)
    add_test(NAME ${_ctest_name}
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILE_COMMANDS=${CMAKE_BINARY_DIR}/compile_commands.json
            -P ${CMAKE_CURRENT_SOURCE_DIR}/artifacts/single_eh_model.cmake
    )
    set_tests_properties(${_ctest_name} PROPERTIES LABELS "cmake" TIMEOUT 60)
endif()
# LumexLib-source-revision.rev (publish_distr, the install hook) on a library
# of this tree: commits, symbol keys, and foreign symbols told apart.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND AND TARGET LumexCore_utility AND TARGET LumexCore_contracts)
    get_target_property(_lumex_rev_type LumexCore_utility TYPE)
    if(_lumex_rev_type STREQUAL "SHARED_LIBRARY")
        if(MSVC)
            set(_lumex_rev_symbols "$<TARGET_PDB_FILE:LumexCore_utility>")
            set(_lumex_rev_other "$<TARGET_PDB_FILE:LumexCore_contracts>")
        else()
            set(_lumex_rev_symbols "$<TARGET_FILE:LumexCore_utility>.debug")
            set(_lumex_rev_other "$<TARGET_FILE:LumexCore_contracts>.debug")
        endif()
        lumex_test_name(_ctest_name source_revision_listing)
        add_test(NAME ${_ctest_name}
            COMMAND ${CMAKE_COMMAND}
                -DPYTHON=${Python3_EXECUTABLE}
                -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
                -DWORK_DIR=${CMAKE_BINARY_DIR}/c/source_revision
                "-DLIBRARY=$<TARGET_FILE:LumexCore_utility>"
                "-DSYMBOLS=${_lumex_rev_symbols}"
                "-DOTHER_SYMBOLS=${_lumex_rev_other}"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/artifacts/source_revision_listing.cmake
        )
        set_tests_properties(${_ctest_name} PROPERTIES LABELS "cmake" TIMEOUT 120)
        # LumexLib-build-info.json over two libraries of this tree (LumexBuildInfo).
        if(LUMEX_GENERATE_BUILD_INFO AND _lumex_build_info_problem)
            lumex_test_name(_ctest_name build_info_report)
            add_test(NAME ${_ctest_name}
                COMMAND ${CMAKE_COMMAND} -E echo
                    "LUMEX_BUILD_INFO_SKIP: ${_lumex_build_info_problem}")
            set_tests_properties(${_ctest_name} PROPERTIES
                LABELS "cmake" SKIP_REGULAR_EXPRESSION "LUMEX_BUILD_INFO_SKIP")
        elseif(LUMEX_GENERATE_BUILD_INFO)
            lumex_test_name(_ctest_name build_info_report)
            add_test(NAME ${_ctest_name}
                COMMAND ${CMAKE_COMMAND}
                    -DPYTHON=${Python3_EXECUTABLE}
                    -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
                    -DBINARY_DIR=${CMAKE_BINARY_DIR}
                    -DWORK_DIR=${CMAKE_BINARY_DIR}/c/build_info
                    "-DEXPECTED_LEVEL=${LUMEX_OPTIMIZATION_LEVEL}"
                    "-DEXPECTED_LTO=${LUMEX_ENABLE_LTO}"
                    "-DLIBRARY=$<TARGET_FILE:LumexCore_utility>"
                    "-DOTHER_LIBRARY=$<TARGET_FILE:LumexCore_contracts>"
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/artifacts/library_build_info_report.cmake
            )
            set_tests_properties(${_ctest_name} PROPERTIES LABELS "cmake" TIMEOUT 180)
        endif()
    endif()
endif()
# The vendored Boost.Context stays static under the Visual Studio generator
# even if a consumer enables DLL linkage for Boost or for Boost.Context.
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" AND NOT MSVC_VERSION LESS 1930)
    if(MSVC_VERSION LESS 1950)
        set(_lumex_vs_generator "Visual Studio 17 2022")
    else()
        set(_lumex_vs_generator "Visual Studio 18 2026")
    endif()
    foreach(_scope all context)
        string(TOUPPER "${_scope}" _boost_scope)
        lumex_test_name(_ctest_name consumer_third_party_vs_generator_${_scope})
        add_test(NAME ${_ctest_name}
            COMMAND ${CMAKE_COMMAND}
                "-DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}"
                "-DWORK_DIR=${CMAKE_BINARY_DIR}/c/vs_gen_${_scope}"
                "-DVS_GENERATOR=${_lumex_vs_generator}"
                "-DDYN_LINK_MACRO=BOOST_${_boost_scope}_DYN_LINK"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/consumer/third_party_vs_generator.cmake
        )
        set_tests_properties(${_ctest_name} PROPERTIES
            LABELS "cmake;consumer"
            TIMEOUT 900
            RUN_SERIAL TRUE
        )
    endforeach()
endif()
lumex_add_consumer_test(consumer_third_party_coexistence third_party_coexistence)

# expected without exceptions: value () terminates, no try block remains. The
# real -fno-exceptions build at C++11 and C++20 (GCC, Clang; skipped on MSVC),
# and the macro LUMEX_EXPECTED_HAS_EXCEPTIONS=0 with exceptions on at C++17
# (every compiler).
lumex_add_consumer_test(consumer_expected_no_exceptions_cxx11
    expected_no_exceptions
    -DEXPECTED_NO_EXCEPTIONS_MODE=compiler -DEXPECTED_NO_EXCEPTIONS_STD=11
    -DBUILD_TARGET=expected_no_exceptions_consumer)
lumex_add_consumer_test(consumer_expected_no_exceptions_cxx20
    expected_no_exceptions
    -DEXPECTED_NO_EXCEPTIONS_MODE=compiler -DEXPECTED_NO_EXCEPTIONS_STD=20
    -DBUILD_TARGET=expected_no_exceptions_consumer)
lumex_add_consumer_test(consumer_expected_no_exceptions_macro_cxx17
    expected_no_exceptions
    -DEXPECTED_NO_EXCEPTIONS_MODE=macro -DEXPECTED_NO_EXCEPTIONS_STD=17
    -DBUILD_TARGET=expected_no_exceptions_consumer)
# math without exceptions: checked_narrow_cast terminates where it throws
# std::out_of_range, and the header has no throw left. The compiler without
# exceptions (-fno-exceptions, or /EHs-c- on cl.exe) at C++11 and C++20, and
# the macro LUMEX_MATH_HAS_EXCEPTIONS=0 with exceptions on at C++17 (every
# compiler).
lumex_add_consumer_test(consumer_math_no_exceptions_cxx11
    math_no_exceptions
    -DMATH_NO_EXCEPTIONS_MODE=compiler -DMATH_NO_EXCEPTIONS_STD=11
    -DBUILD_TARGET=math_no_exceptions_consumer)
lumex_add_consumer_test(consumer_math_no_exceptions_cxx20
    math_no_exceptions
    -DMATH_NO_EXCEPTIONS_MODE=compiler -DMATH_NO_EXCEPTIONS_STD=20
    -DBUILD_TARGET=math_no_exceptions_consumer)
lumex_add_consumer_test(consumer_math_no_exceptions_macro_cxx17
    math_no_exceptions
    -DMATH_NO_EXCEPTIONS_MODE=macro -DMATH_NO_EXCEPTIONS_STD=17
    -DBUILD_TARGET=math_no_exceptions_consumer)
# One program with a -fno-exceptions unit and an exception enabled one: value ()
# is always inlined, so in both link orders, at -O0, -O2 and -O2 -fno-inline,
# the exception enabled unit throws and the other terminates (GCC, Clang; cl.exe
# and clang-cl at /O2 only). Only value () is covered here; the operations that
# put the old contents back are covered by the _strong_guarantee fixture below.
foreach(_order IN ITEMS LIB_FIRST MAIN_FIRST)
    foreach(_opt IN ITEMS O0 O2 O2NI)
        string(TOLOWER "${_order}_${_opt}" _suffix)
        lumex_add_consumer_test(consumer_expected_mixed_exceptions_${_suffix}
            expected_mixed_exceptions -DMIX_ORDER=${_order} -DMIX_OPT=${_opt})
    endforeach()
endforeach()
# The same program for the operations that put the old contents back
# (emplace_error, the assignments, swap): a type whose constructor throws, the
# old contents intact and every object destroyed once in the unit with
# exceptions, whichever unit the linker meets first, reached through the member
# functions and the free swap from functions that are not inline (an inline
# helper in between is weak again and outside the guarantee). GCC, Clang and
# clang-cl at -O0 (/Od), -O2 and -O2 without inlining (/O2 /Ob0); cl.exe at /O2
# only.
foreach(_order IN ITEMS LIB_FIRST MAIN_FIRST)
    foreach(_opt IN ITEMS O0 O2 O2NI)
        string(TOLOWER "${_order}_${_opt}" _suffix)
        lumex_add_consumer_test(consumer_expected_mixed_strong_guarantee_${_suffix}
            expected_mixed_strong_guarantee -DMIX_ORDER=${_order}
            -DMIX_OPT=${_opt})
    endforeach()
endforeach()
# optional without exceptions: every form of value () terminates and the header
# has no throw left. The compiler without exceptions (-fno-exceptions, or
# /EHs-c- on cl.exe) at C++11 and C++20, and the macro
# LUMEX_OPTIONAL_HAS_EXCEPTIONS=0 with exceptions on at C++17 (every compiler).
lumex_add_consumer_test(consumer_optional_no_exceptions_cxx11
    optional_no_exceptions
    -DOPTIONAL_NO_EXCEPTIONS_MODE=compiler -DOPTIONAL_NO_EXCEPTIONS_STD=11
    -DBUILD_TARGET=optional_no_exceptions_consumer)
lumex_add_consumer_test(consumer_optional_no_exceptions_cxx20
    optional_no_exceptions
    -DOPTIONAL_NO_EXCEPTIONS_MODE=compiler -DOPTIONAL_NO_EXCEPTIONS_STD=20
    -DBUILD_TARGET=optional_no_exceptions_consumer)
lumex_add_consumer_test(consumer_optional_no_exceptions_macro_cxx17
    optional_no_exceptions
    -DOPTIONAL_NO_EXCEPTIONS_MODE=macro -DOPTIONAL_NO_EXCEPTIONS_STD=17
    -DBUILD_TARGET=optional_no_exceptions_consumer)
# One program with a -fno-exceptions unit and an exception enabled one: value ()
# is always inlined, so in both link orders, at -O0, -O2 and -O2 -fno-inline,
# the second unit keeps throwing and the first terminates (GCC, Clang; cl.exe and
# clang-cl at /O2 only: without inlining cl.exe keeps one copy and the units must
# agree on the exception mode).
foreach(_order IN ITEMS LIB_FIRST MAIN_FIRST)
    foreach(_opt IN ITEMS O0 O2 O2NI)
        string(TOLOWER "${_order}_${_opt}" _suffix)
        lumex_add_consumer_test(consumer_optional_mixed_exceptions_${_suffix}
            optional_mixed_exceptions -DMIX_ORDER=${_order} -DMIX_OPT=${_opt})
    endforeach()
endforeach()
# span without exceptions: at () with an index out of range terminates, as the
# optional above (the compiler without exceptions at C++11 and C++20, the macro
# LUMEX_SPAN_HAS_EXCEPTIONS=0 at C++17), and a program that mixes units with and
# without exceptions keeps each unit's behavior in both link orders.
lumex_add_consumer_test(consumer_span_no_exceptions_cxx11
    span_no_exceptions
    -DSPAN_NO_EXCEPTIONS_MODE=compiler -DSPAN_NO_EXCEPTIONS_STD=11
    -DBUILD_TARGET=span_no_exceptions_consumer)
lumex_add_consumer_test(consumer_span_no_exceptions_cxx20
    span_no_exceptions
    -DSPAN_NO_EXCEPTIONS_MODE=compiler -DSPAN_NO_EXCEPTIONS_STD=20
    -DBUILD_TARGET=span_no_exceptions_consumer)
lumex_add_consumer_test(consumer_span_no_exceptions_macro_cxx17
    span_no_exceptions
    -DSPAN_NO_EXCEPTIONS_MODE=macro -DSPAN_NO_EXCEPTIONS_STD=17
    -DBUILD_TARGET=span_no_exceptions_consumer)
foreach(_order IN ITEMS LIB_FIRST MAIN_FIRST)
    foreach(_opt IN ITEMS O0 O2 O2NI)
        string(TOLOWER "${_order}_${_opt}" _suffix)
        lumex_add_consumer_test(consumer_span_mixed_exceptions_${_suffix}
            span_mixed_exceptions -DMIX_ORDER=${_order} -DMIX_OPT=${_opt})
    endforeach()
endforeach()
# The one switch of the library, LUMEX_HAS_EXCEPTIONS, and the macro of each
# module that defaults to it (exceptions stay on): the default, the shared
# switch as 0 (every module terminates, smart_ptr and the string view inserter
# keep their try blocks), a module macro that overrides the switch both ways.
foreach(_mode IN ITEMS default shared_zero override_expected override_optional
                       override_span override_string_view)
    lumex_add_consumer_test(consumer_exceptions_switch_${_mode}
        exceptions_switch -DSWITCH_MODE=${_mode}
        -DBUILD_TARGET=exceptions_switch_consumer)
endforeach()
# The same macros without exceptions: the switch and each module macro defined as
# 1 under -fno-exceptions (MSVC /EHs-c-) stop the compilation with the #error of
# that macro, 0 compiles, and 1 compiles with exceptions on.
lumex_test_name(_ctest_name consumer_exceptions_switch_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=exceptions_switch_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/exceptions_switch_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)
# Exported functions do not depend on the C++ standard: the library at one
# standard and the consumer at another link, both ways (base64, XML and
# exceptions, through their inline wrappers).
lumex_add_consumer_test(consumer_standard_mismatch_lib11_consumer20
    standard_mismatch -DLIB_STD=11 -DCONSUMER_STD=20)
lumex_add_consumer_test(consumer_standard_mismatch_lib20_consumer11
    standard_mismatch -DLIB_STD=20 -DCONSUMER_STD=11)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    lumex_add_consumer_test(consumer_standard_mismatch_crc_static crc_static)
endif()
# std::hash of the string views is one value in every standard: a set filled
# by a C++11 unit is searched by a C++17 (and C++20) program.
lumex_add_consumer_test(consumer_string_view_hash_standard_mismatch
    string_view_hash_standard_mismatch)
# The string views compile without exceptions (the throwing paths terminate)
# and still throw std::out_of_range with them.
lumex_add_consumer_test(consumer_string_view_no_exceptions_cxx11
    string_view_no_exceptions -DSV_STD=11 -DSV_EXCEPTIONS=OFF)
lumex_add_consumer_test(consumer_string_view_no_exceptions_cxx17
    string_view_no_exceptions -DSV_STD=17 -DSV_EXCEPTIONS=OFF)
lumex_add_consumer_test(consumer_string_view_exceptions_cxx11
    string_view_no_exceptions -DSV_STD=11 -DSV_EXCEPTIONS=ON)
lumex_add_consumer_test(consumer_string_view_no_exceptions_cxx20
    string_view_no_exceptions -DSV_STD=20 -DSV_EXCEPTIONS=OFF)
# One program with a -fno-exceptions unit and an exception enabled one: the
# bodies that depend on the exception mode are inlined, so both link orders
# keep the throwing at () and the badbit of operator<< in the second unit.
lumex_add_consumer_test(consumer_string_view_mixed_exceptions_lib_first
    string_view_mixed_exceptions -DMIX_ORDER=LIB_FIRST)
lumex_add_consumer_test(consumer_string_view_mixed_exceptions_main_first
    string_view_mixed_exceptions -DMIX_ORDER=MAIN_FIRST)
# Before C++20 the lock-based atomic smart pointers sleep on a table in a
# function-local static; two shared libraries built with hidden visibility
# must share it (skipped on Windows, where DLLs cannot).
lumex_add_consumer_test(consumer_atomic_cross_module atomic_cross_module)
# The lock-free atomic smart pointers against reclamation: the engine and the
# cell are built into the executable with test hooks, threads are stalled at
# named places and the allocator hands a freed block out again at once; an
# allocation failure inside a noexcept operation must end in std::terminate.
lumex_add_consumer_test(consumer_atomic_lock_free_hooks atomic_lock_free_hooks)
# core/hazard_pointer: the deterministic tests of the Dekker race (the engine is
# built with test hooks and threads are stalled at named points), two shared
# libraries that share one domain, hazard pointers in static constructors and
# destructors and in thread-local destructors.
lumex_add_consumer_test(consumer_hazard_pointer_hooks hazard_pointer_hooks)
# The same tests built with ThreadSanitizer, which sees the ordering of the
# held interleavings too (the pop lock of the slot pool must release what the
# pop read). GCC runs through `setarch -R`: its runtime cannot map its shadow
# with ASLR on. GCC or Clang on a non-Windows host only; elsewhere the fixture
# skips.
set(_hp_hooks_tsan_prefix "")
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    find_program(LUMEX_SETARCH_PROGRAM NAMES setarch)
    if(LUMEX_SETARCH_PROGRAM)
        set(_hp_hooks_tsan_prefix
            ${LUMEX_SETARCH_PROGRAM} ${CMAKE_HOST_SYSTEM_PROCESSOR} -R)
    endif()
endif()
lumex_add_consumer_test(consumer_hazard_pointer_hooks_tsan hazard_pointer_hooks
    -DSANITIZE=thread RUN_PREFIX ${_hp_hooks_tsan_prefix})
lumex_add_consumer_test(consumer_hazard_pointer_two_modules
    hazard_pointer_two_modules)
lumex_add_consumer_test(consumer_hazard_pointer_static_destruction
    hazard_pointer_static_destruction)
# A program that replaces only the throwing operator new and delete (with a
# block header) must not see the engine's internal storage: the thread cache and
# the scan table come from malloc/free (libstdc++ before GCC 9 does not route
# new (std::nothrow) to a replaced operator new).
lumex_add_consumer_test(consumer_hazard_pointer_throwing_new_only
    hazard_pointer_throwing_new_only)
# core/contracts: the semantic of the build (the CMake option
# LUMEX_CONTRACTS_SEMANTIC) reaches a consumer of lumex::contracts and behaves as
# that semantic, a translation unit may override it; one violation handler per
# process across an executable and a shared library.
foreach(_semantic IN ITEMS ignore observe enforce quick_enforce p2900)
    lumex_add_consumer_test(consumer_contracts_build_semantic_${_semantic}
        contracts_build_semantic -DSEMANTIC=${_semantic})
endforeach()
lumex_add_consumer_test(consumer_contracts_two_modules contracts_two_modules)
# The framing error category is one per process: an error code made in a DLL
# equals the enumerator in the executable.
lumex_add_consumer_test(consumer_framing_two_modules framing_two_modules)
# The header-only codecs compile without a warning in a strict consumer.
lumex_add_consumer_test(consumer_framing_warnings framing_warnings)
lumex_add_consumer_test(consumer_framing_warnings_debug framing_warnings
    BUILD_TYPE Debug)
# Every observer of expected, value () of a const object included, compiles
# without a warning in a strict consumer (cl /W4 /WX: C4702 once).
lumex_add_consumer_test(consumer_expected_warnings expected_warnings)
# Every form of optional::value (), the constexpr ones included, compiles without
# a warning in a strict consumer (cl /W4 /WX: C4702 once).
lumex_add_consumer_test(consumer_optional_warnings optional_warnings)
# Every element accessor of span, at () of a const span included, compiles without
# a warning in a strict consumer (cl /W4 /WX: C4702 once).
lumex_add_consumer_test(consumer_span_warnings span_warnings)
# The same for the string views (at () and substr () once ended in a comma
# operand), and without inlining too: that warning shows at /Od and /Ob0 and not
# at /O2, so the warnings fixtures of the value types also build in Debug.
lumex_add_consumer_test(consumer_string_view_warnings string_view_warnings)
lumex_add_consumer_test(consumer_expected_warnings_debug expected_warnings
    BUILD_TYPE Debug)
lumex_add_consumer_test(consumer_optional_warnings_debug optional_warnings
    BUILD_TYPE Debug)
lumex_add_consumer_test(consumer_span_warnings_debug span_warnings
    BUILD_TYPE Debug)
lumex_add_consumer_test(consumer_string_view_warnings_debug
    string_view_warnings BUILD_TYPE Debug)
# The protocol category is one per process, like the framing one.
lumex_add_consumer_test(consumer_protocol_two_modules protocol_two_modules)
# Every macro and template of the protocol DSL in a strict consumer.
lumex_add_consumer_test(consumer_protocol_warnings protocol_warnings)
lumex_add_consumer_test(consumer_protocol_warnings_debug protocol_warnings
    BUILD_TYPE Debug)
# Without LUMEX_PROTOCOL_WITH_JSON the module works without JSON, the macro is
# not defined, and the JSON header refuses to compile with its own message.
lumex_add_consumer_test(consumer_protocol_without_json protocol_without_json)
# lumex_protocol_generate writes the table of a protocol from a JSON or XML
# description at build time (Scripts/ProtocolTools): a consumer with the library
# as a subdirectory generates, builds and runs one; the second case installs the
# package, moves the prefix and drives a consumer of the installed package
# through a build, a second build that changes nothing, an edited and a broken
# description, CHECK_IN and a missing file (label install: it is a nested
# install of the library).
find_package(Python3 3.8 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    lumex_test_name(_ctest_name compile_script_parallel_jobs)
    add_test(NAME ${_ctest_name}
        COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/compile_py/check_parallel_jobs.py"
            "${LumexLib_SOURCE_DIR}/compile.py")
    set_tests_properties(${_ctest_name} PROPERTIES LABELS "cmake" TIMEOUT 30)
    lumex_test_name(_ctest_name source_revision_roots)
    add_test(NAME ${_ctest_name}
        COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/artifacts/source_revision_roots.py" "${CMAKE_COMMAND}")
    set_tests_properties(${_ctest_name} PROPERTIES
        LABELS "cmake" TIMEOUT 120 SKIP_RETURN_CODE 77)
    lumex_add_consumer_test(consumer_protocol_generate protocol_generate
        -DPython3_EXECUTABLE=${Python3_EXECUTABLE})
    lumex_add_consumer_test(install_protocol_generate install_protocol_generate
        -DPython3_EXECUTABLE=${Python3_EXECUTABLE})
    lumex_test_name(_ctest_name install_protocol_generate)
    set_property(TEST ${_ctest_name} APPEND PROPERTY LABELS install)
else()
    message(STATUS "Skipping consumer_protocol_generate: no Python 3.8 interpreter")
endif()
# Evaluate each Conan component in isolation, with no installed Conan or SDK.
if(Python3_Interpreter_FOUND)
    lumex_test_name(_ctest_name conan_static)
    add_test(NAME ${_ctest_name}
        COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/artifacts/conan_static.py")
    set_tests_properties(${_ctest_name} PROPERTIES LABELS "cmake" TIMEOUT 30
        ENVIRONMENT "LUMEX_TEST_CMAKE=${CMAKE_COMMAND}")
endif()
# A protocol table compiles after <windows.h> (Windows) or the usual POSIX
# headers, with every platform macro they define still defined.
lumex_add_consumer_test(consumer_protocol_platform_macros
    protocol_platform_macros)
# Every overload of the UTF-8 validation and every vector routine that the
# build has compile without a warning in a strict consumer, with the routines
# and with LUMEX_UNICODE_UTF8_VALIDATE_NO_SIMD, through the header alone and
# through the unicode umbrella.
lumex_add_consumer_test(consumer_unicode_warnings unicode_warnings)
lumex_add_consumer_test(consumer_unicode_warnings_debug unicode_warnings
    BUILD_TYPE Debug)
# One program with a unit built for AVX2 (-mavx2, /arch:AVX2), a plain unit and
# a unit with LUMEX_UNICODE_UTF8_VALIDATE_NO_SIMD, in both link orders and at
# -O0 (/Od): the entities of the validation are named after the mode and the
# instruction set of the unit, so each unit runs its own routine, and the plain
# ones never run VEX code of the AVX2 unit.
lumex_add_consumer_test(consumer_unicode_mixed_flags_isa_first
    unicode_mixed_flags -DMIX_ORDER=ISA_FIRST)
lumex_add_consumer_test(consumer_unicode_mixed_flags_plain_first
    unicode_mixed_flags -DMIX_ORDER=PLAIN_FIRST)
# The same on a CPU without AVX (an emulated Core 2, which has SSSE3 only): a
# shared copy built with VEX encodings dies there with SIGILL, and a case that
# is not emulated fails by the variant that the test names. Needs qemu-x86_64
# (qemu-user) on a 64-bit x86 Linux host, qemu-i386 on a 32-bit one.
set(_lumex_qemu_x86 "")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux"
   AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|i[3-6]86|x86)$"
   AND NOT CMAKE_CROSSCOMPILING)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        find_program(LUMEX_QEMU_X86_64 qemu-x86_64)
        set(_lumex_qemu_x86 "${LUMEX_QEMU_X86_64}")
    else()
        find_program(LUMEX_QEMU_I386 qemu-i386)
        set(_lumex_qemu_x86 "${LUMEX_QEMU_I386}")
    endif()
endif()
if(_lumex_qemu_x86)
    foreach(_order isa_first plain_first)
        string(TOUPPER ${_order} _order_upper)
        lumex_add_consumer_test(consumer_unicode_mixed_flags_${_order}_without_avx
            unicode_mixed_flags -DMIX_ORDER=${_order_upper}
            RUN_PREFIX ${_lumex_qemu_x86} -cpu Conroe)
        lumex_test_name(_ctest_name consumer_unicode_mixed_flags_${_order}_without_avx)
        set_tests_properties(${_ctest_name} PROPERTIES
            ENVIRONMENT "LUMEX_FIXTURE_EXPECT_VARIANT=ssse3")
    endforeach()
endif()
# serial never needs transport (decision A of the transport spec).
lumex_add_consumer_test(consumer_serial_without_transport serial_without_transport)
# An executable and a DLL share one io_context; each has its own transport
# category and log slot, and is_transport_error matches across them (G6).
lumex_add_consumer_test(consumer_transport_two_modules transport_two_modules)
# Every public transport header and token style compiles without a warning in
# a strict consumer.
lumex_add_consumer_test(consumer_transport_warnings transport_warnings)
lumex_add_consumer_test(consumer_transport_warnings_debug transport_warnings
    BUILD_TYPE Debug)
# The libraries of every module compile at C++20 with LUMEX_WERROR ON, as
# create_release.sh builds them: a pinned standard adds -Wswitch-default and
# -Wswitch-enum to the library targets, which no scoped tree has.
lumex_add_consumer_test(consumer_library_werror_cxx20 library_werror_cxx20)
# The framed adapters need the framing module and add no required edge: the
# transport builds, runs and leaves them out with LUMEX_BUILD_FRAMING OFF.
lumex_add_consumer_test(consumer_transport_without_framing
    transport_without_framing)
# The header-only modules, including smart_ptr with debug checks, compile
# from an install prefix built with LUMEX_BUILD_UTILITY OFF: the core/utility
# headers they include are installed whatever that option says.
lumex_add_consumer_test(install_header_only_without_utility
    install_header_only_without_utility)
# The optional number parser works from an install without fmt or a logger.
lumex_add_consumer_test(install_string_parse install_string_parse)
lumex_test_name(_ctest_name install_string_parse)
set_property(TEST ${_ctest_name} APPEND PROPERTY LABELS install)
# Install a Windows archive package and link without the build tree or JSON.
if(WIN32)
    lumex_add_consumer_test(install_static install_static)
    lumex_test_name(_ctest_name install_static)
    set_property(TEST ${_ctest_name} APPEND PROPERTY LABELS install)
endif()
# The layout of the package (user, 2026-11-05): the examples and the benchmarks
# as sources under share/, per module, each directory a project of its own that
# builds against the installed package. The header-only modules need no library
# build; the all-modules case installs everything, finds it with
# find_package (LumexLib) and builds the directories that had pre-existing
# defects. The install is its own nested build: label install, so that
# ctest -LE install leaves the second one out.
lumex_add_consumer_test(install_share_layout_header_only install_share_layout
    -DLUMEX_INSTALL_CASE_PROFILE=header_only)
lumex_add_consumer_test(install_share_layout_all_modules install_share_layout
    -DLUMEX_INSTALL_CASE_PROFILE=all_modules
    -DPython3_EXECUTABLE=${Python3_EXECUTABLE})
foreach(_install_case install_share_layout_header_only install_share_layout_all_modules)
    lumex_test_name(_ctest_name ${_install_case})
    set_property(TEST ${_ctest_name} APPEND PROPERTY LABELS install)
endforeach()

# LumexFormat compile-time checks: bad literal format strings must not
# compile at C++20 (consteval), good ones must. Header-only, so the fixture
# only includes the source tree and runs try_compile while configuring.
lumex_test_name(_ctest_name format_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=format_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/format_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)

# LUMEX_MATH_CONSTANTS_* compile-time checks: the constants are double
# literals, so the uses a literal rejects (an address, a non-const reference,
# an assignment, a modulo, a narrowing in braces, a value in an #if), a suffix
# that is not a floating one and a float or long double literal compared with
# the double macro must not compile with warnings as errors; valid use must.
lumex_test_name(_ctest_name math_constants_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=math_constants_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/math_constants_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)

# Ordering classes (LumexOrdering.hpp) and the three-way part of the safe
# comparator compile-time checks: the uses the standard orderings reject (a
# default constructor, a relational operator between two orderings or against
# a number other than the literal 0, a conversion to a stronger category) and
# the static assertions of the comparator must not compile with warnings as
# errors; valid use must.
lumex_test_name(_ctest_name ordering_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=ordering_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/ordering_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)

# atomic_shared_ptr / atomic_weak_ptr compile-time checks: discarded load ()
# and is_lock_free () results (nodiscard) and, with the diagnose_if attribute,
# constant memory orders the standard forbids must not compile with warnings
# as errors; valid use must.
lumex_test_name(_ctest_name atomic_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=atomic_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/atomic_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)

# LUMEX_DEFINE_FIELD_NAMES compile-time checks: a registration that does not
# match the aggregate (a wrong number of names, a name that is no member, an
# array member, a second registration) and a use of names, get or to_json
# without the registration where the standard gives no automatic source must
# be refused with the message of their own check; valid use must compile.
lumex_test_name(_ctest_name field_names_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=field_names_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/field_names_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)

# Protocol DSL compile-time checks: a row or layout whose field names differ
# in number from its fields, a row identifier that is a platform macro name
# (DELETE without X_AS, in a table and through
# LUMEX_PROTOCOL_CHECK_IDENTIFIERS), two reply types, an option given twice,
# a value that is no option and a type that is no field must not compile;
# the valid table must. Header-only: try_compile while configuring.
lumex_test_name(_ctest_name protocol_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=protocol_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/protocol_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)

# Timer seam compile-time checks: a std::chrono::steady_clock time point
# given to the seam (its time points are of timing::timer_clock) and the
# removed device_watcher constructors must not compile; valid use must.
# Header-only use: try_compile while configuring.
lumex_test_name(_ctest_name timing_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=timing_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/timing_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)

# Dialogue vocabulary compile-time checks: a reply kind, a row option or a
# protocol option the dialogue cannot use (a part that is no field or row, a
# row of another protocol, an edge of a row without stream, a field out of
# range, a correlation without what it needs, an option given twice) must not
# compile, most of them when the index of the table is built; the valid table
# must. Header-only use: try_compile while configuring.
lumex_test_name(_ctest_name dialogue_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=dialogue_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/dialogue_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)

# span compile-time checks: the uses std::span rejects (a discarded result,
# a constructor its constraints remove, an out-of-range static subview, an
# implicit conversion the standard makes explicit) must not compile with
# warnings as errors; valid use must.
lumex_test_name(_ctest_name span_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=span_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/span_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)

# The compiled targets of the library define LUMEX_SPAN_NO_MISMATCH_GUARD, so
# their translation units do not record LUMEX_SPAN_CHECKS for the MSVC linker
# (a program built with another value still links against the prebuilt
# modules); a consumer's translation unit keeps the record. Checked on the
# target properties and with a probe compiled both ways, on every compiler.
lumex_test_name(_ctest_name consumer_span_mismatch_guard)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=span_mismatch_guard
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/span_mismatch_guard
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)

# smart_ptr compile-time checks: the uses the interface rejects (a pointer of
# the wrong type, implicit conversions to and from std::shared_ptr, a class
# with only std::enable_shared_from_this, the array forms of make_shared,
# operators an element type does not have, forbidden casts) must not compile
# with warnings as errors; valid use, and the std base with its allow macro,
# must.
lumex_test_name(_ctest_name smart_ptr_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=smart_ptr_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/smart_ptr_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)

# lumex::path compile-time checks: a lumex path converts to std::string only
# explicitly (the implicit conversion made `std_path = lumex_path;` ambiguous on
# POSIX), so every implicit use must be refused at every standard, while the
# explicit forms and the three ways to make a std::filesystem::path from a
# lumex path (C++17) compile.
lumex_test_name(_ctest_name path_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=path_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/path_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)

# The long runs of the hazard pointer stress tests are outside the default run:
# CTest label soak (the ABA structures for LUMEX_HP_SOAK_SECONDS seconds) and
# label tsan (the same under ThreadSanitizer: Clang when there is one, GCC
# through `setarch x86_64 -R` otherwise, since GCC's runtime cannot map its
# shadow with ASLR on). Select them with `ctest -L soak` / `ctest -L tsan`.
if(LUMEX_BUILD_SOAK_TESTS)
    function(lumex_add_hazard_pointer_soak_test name label seconds sanitize compiler)
        lumex_test_name(_ctest_name ${name})
        add_test(NAME ${_ctest_name}
            COMMAND ${CMAKE_COMMAND}
                -DCASE=hazard_pointer_soak
                -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
                -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/${name}
                -DGENERATOR=${CMAKE_GENERATOR}
                -DCXX_COMPILER=${compiler}
                "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
                -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
                "-DBUILD_RPATH=${_LUMEX_CONSUMER_RPATH}"
                -DBUILD_TYPE=Release
                "-DEXTRA_ARGS=-DSANITIZE=${sanitize}"
                "-DRUN_PREFIX=${ARGN}"
                -P ${_LUMEX_CONSUMER_RUN}
        )
        set_tests_properties(${_ctest_name} PROPERTIES
            LABELS "cmake;consumer;${label}"
            ENVIRONMENT "LUMEX_HP_SOAK_SECONDS=${seconds}"
            TIMEOUT 3600
            SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
            RUN_SERIAL TRUE
        )
    endfunction()
    lumex_add_hazard_pointer_soak_test(hazard_pointer_soak soak 60 none
        ${CMAKE_CXX_COMPILER})
    # ThreadSanitizer: Clang if the build's compiler is one or one is on PATH.
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        set(_tsan_compiler ${CMAKE_CXX_COMPILER})
        set(_tsan_prefix "")
    else()
        find_program(_tsan_clang NAMES clang++)
        if(_tsan_clang)
            set(_tsan_compiler ${_tsan_clang})
            set(_tsan_prefix "")
        else()
            set(_tsan_compiler ${CMAKE_CXX_COMPILER})
            set(_tsan_prefix setarch x86_64 -R)
        endif()
    endif()
    lumex_add_hazard_pointer_soak_test(hazard_pointer_tsan tsan 20 thread
        ${_tsan_compiler} ${_tsan_prefix})
endif()

# 128-bit compare-and-swap layer (core/atomic/dwcas): the misuse the types
# stop (discarded results, copies, numbers for values, stores through a const
# word, a packed layout), the layer not declared with
# LUMEX_ATOMIC_DISABLE_DWCAS, and the configuration header under simulated
# predefined macros (AArch64, MSVC, 32-bit, an unknown compiler, forced
# backends).
lumex_test_name(_ctest_name dwcas_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=dwcas_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/dwcas_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)

# hazard_pointer compile-time checks: the uses [saferecl.hp] rejects (a type
# that is not hazard-protectable, a copy of a holder, a discarded result, the
# protected members of the base, a wrong deleter, a batch over the wrong span)
# must not compile with warnings as errors; valid use must.
lumex_test_name(_ctest_name hazard_pointer_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=hazard_pointer_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/hazard_pointer_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)

# contracts compile-time checks: the uses the module rejects (a predicate that
# does not convert to bool, also under ignore; no predicate; a wrong or
# capturing handler; a failing assertion in constant evaluation; a word that is
# not a semantic) must not compile with warnings as errors; valid use must, with
# every semantic, under strict warnings.
lumex_test_name(_ctest_name contracts_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=contracts_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/contracts_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)

# Header hygiene at every standard (C++11 to C++20): a header does not depend
# on the Lumex header before it (LumexTime before LumexGenerators and back) and
# compiles without a warning under the strict flags of a consumer. Header-only
# translation units, built with try_compile while configuring.
lumex_test_name(_ctest_name hygiene_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=hygiene_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/hygiene_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)

# expected umbrella global-name checks: the umbrella has no global
# `unexpected` (the MinGW runtime declares a function of that name in <eh.h>)
# and no global `in_place`, so a program's own `unexpected` next to it compiles
# and the removed names do not; the names that stay global are the names of
# the module.
lumex_test_name(_ctest_name expected_compile_checks)
add_test(NAME ${_ctest_name}
    COMMAND ${CMAKE_COMMAND}
        -DCASE=expected_compile_checks
        -DLUMEX_SOURCE_DIR=${LumexLib_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer/expected_compile_checks
        -DGENERATOR=${CMAKE_GENERATOR}
        -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
        -DCLANG_STDLIB=${LUMEX_CLANG_STDLIB}
        -DBUILD_TYPE=Release
        -DCONFIGURE_ONLY=ON
        -P ${_LUMEX_CONSUMER_RUN}
)
set_tests_properties(${_ctest_name} PROPERTIES
    LABELS "cmake;consumer"
    TIMEOUT 900
    SKIP_REGULAR_EXPRESSION "LUMEX_CONSUMER_SKIP"
)
