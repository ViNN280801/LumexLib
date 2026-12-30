# cmake/LumexBuild.cmake
#
# Wraps CMakeRoutines for LumexLib compiled targets. Include after project()
# and cmake/LumexOptions.cmake. Call lumex_configure_all_compiled_targets()
# after every add_subdirectory so newly created STATIC/SHARED/OBJECT/EXECUTABLE
# targets get warnings + PORTABLE (or the selected) optimization flags.
# When any LUMEX_USE_*SAN is ON, the same CMakeRoutines sanitizer flags
# land on libraries, examples, test executables, and vendored gtest.
# Release/MinSizeRel + any sanitizer is a WARNING (RelWithDebInfo minimum,
# Debug recommended). VersionConfig, BuildInfoPrinter, StaticAnalysis,
# MaximumStandardCompliance, and utils (CompileCommands, BuildTiming,
# GenerateBuildInfo, WarningSuppression, RecursiveSourceCollection) are
# included here. MsvcVcvarsConfig must stay in the root CMakeLists.txt
# before project().
#
# Do not pass STANDARD to configure_compiler_flags: a project-wide C++
# standard breaks base64 Decoder/Validator (#if __cplusplus signature split).
# Do not include HardwareOptimization.cmake: its defaults enable native/AVX.
# Do not replace cmake/LibraryVersioning.cmake with the CMakeRoutines copy:
# the local file has the clang-cl + Ninja rc.exe / EXTERNAL_OBJECT workaround.

include_guard(GLOBAL)

include(core/CompilerFlags)
include(core/WindowsVersionConfig)
include(core/VersionConfig)
include(optimizations/OptimizationLevelConfig)
include(utils/CompileCommandsConfig)
include(utils/BuildTiming)
include(utils/GenerateBuildInfo)
include(utils/WarningSuppression)
include(utils/RecursiveSourceCollection)
include(testing/SanitizersConfig)
include(analysis/StaticAnalysisConfig)
include(analysis/MaximumStandardCompliance)
include(dependencies/StdFilesystem)
include(deployment/BuildInfoPrinter)
include(deployment/ToolchainRuntimeRpath)
include("${CMAKE_CURRENT_LIST_DIR}/LumexSanitizerBuildType.cmake")

set(_LUMEX_CMAKE_ROUTINES_UTILS_DIR
  "${PROJECT_SOURCE_DIR}/CMakeRoutines/utils")

configure_version(VERSION "${PROJECT_VERSION}")

if(LUMEX_USE_ASAN AND LUMEX_USE_TSAN)
  message(FATAL_ERROR
    "LUMEX_USE_ASAN and LUMEX_USE_TSAN cannot be used together "
    "(CMakeRoutines SanitizersConfig: shadow memory conflict). "
    "Use separate build trees.")
endif()

if(WIN32 AND LUMEX_USE_TSAN)
  message(FATAL_ERROR
    "LUMEX_USE_TSAN is not supported on Windows. "
    "ThreadSanitizer requires Linux or macOS (GCC/Clang).")
endif()

function(lumex_sanitizers_enabled out_var)
  if(LUMEX_USE_ASAN OR LUMEX_USE_UBSAN OR LUMEX_USE_TSAN)
    set(${out_var} TRUE PARENT_SCOPE)
  else()
    set(${out_var} FALSE PARENT_SCOPE)
  endif()
endfunction()

# The test-only source that lumex_add_tsan_libcxx_support adds.
set(LUMEX_TSAN_LIBCXX_SOURCE
  "${PROJECT_SOURCE_DIR}/lumex/tests/support/LumexTestTsanLibcxx.cpp")

# lumex_add_tsan_libcxx_support(<target>)
#
# For a test or in-tree example executable, never a library. In a
# ThreadSanitizer build with Clang, adds LUMEX_TSAN_LIBCXX_SOURCE to the
# target: libc++ compiles two members of the shared_ptr control block
# (__shared_weak_count::__release_weak and lock) into libc++.so.1 without
# instrumentation, so ThreadSanitizer does not see the ordering of the weak
# count and of weak_ptr::lock () and reports the free of a control block as a
# data race. The file defines the two members again in the executable,
# compiled with the instrumentation; with libstdc++ it is empty.
function(lumex_add_tsan_libcxx_support target)
  if(LUMEX_USE_TSAN AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_sources("${target}" PRIVATE "${LUMEX_TSAN_LIBCXX_SOURCE}")
  endif()
endfunction()

# Same ADDRESS/UNDEFINED/THREAD mix on every compiled target, including
# test executables and vendored gtest. Mixing sanitized tests with
# unsanitized libs (or the reverse) is an ABI / false-positive hole.
function(lumex_apply_sanitizers target_name)
  if(NOT TARGET "${target_name}")
    return()
  endif()

  get_target_property(_aliased "${target_name}" ALIASED_TARGET)
  if(_aliased)
    return()
  endif()

  get_target_property(_imported "${target_name}" IMPORTED)
  if(_imported)
    return()
  endif()

  get_target_property(_type "${target_name}" TYPE)
  if(_type STREQUAL "INTERFACE_LIBRARY" OR _type STREQUAL "UTILITY")
    return()
  endif()

  lumex_sanitizers_enabled(_on)
  if(NOT _on)
    return()
  endif()

  get_target_property(_done "${target_name}" LUMEX_SANITIZERS_CONFIGURED)
  if(_done)
    return()
  endif()

  # clang-cl sets MSVC=TRUE, so configure_sanitizers takes the MSVC
  # branch: ASan may land as /fsanitize=address (LLVM version >= 19.29
  # happens to pass that check), but UBSan is a warning and no flag.
  # Drive the Clang implementation so ASan and UBSan both compile in.
  if(MSVC AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    _configure_clang_sanitizers("${target_name}"
      "${LUMEX_USE_ASAN}" OFF "${LUMEX_USE_TSAN}" "${LUMEX_USE_UBSAN}"
      OFF OFF "" "" "")
  else()
    configure_sanitizers("${target_name}"
      ADDRESS "${LUMEX_USE_ASAN}"
      UNDEFINED "${LUMEX_USE_UBSAN}"
      THREAD "${LUMEX_USE_TSAN}")
  endif()

  # MSVC / clang-cl ASan without debug info emits C5072; reports need symbols.
  if(MSVC AND LUMEX_USE_ASAN)
    target_compile_options("${target_name}" PRIVATE /Zi)
    target_link_options("${target_name}" PRIVATE /DEBUG)
  endif()

  set_property(TARGET "${target_name}" PROPERTY LUMEX_SANITIZERS_CONFIGURED TRUE)
endfunction()

function(lumex_apply_static_analysis target_name)
  if(NOT LUMEX_USE_CLANG_TIDY AND NOT LUMEX_USE_CPPCHECK)
    return()
  endif()

  get_target_property(_done "${target_name}" LUMEX_STATIC_ANALYSIS_CONFIGURED)
  if(_done)
    return()
  endif()

  configure_static_analysis("${target_name}"
    CLANG_TIDY "${LUMEX_USE_CLANG_TIDY}"
    CPPCHECK "${LUMEX_USE_CPPCHECK}"
    PROFILE "${LUMEX_STATIC_ANALYSIS_PROFILE}"
    WARN_AS_ERROR OFF
    HEADER_FILTER "lumex/")

  set_property(TARGET "${target_name}" PROPERTY
    LUMEX_STATIC_ANALYSIS_CONFIGURED TRUE)
endfunction()

# GNU/Clang only. The routine always writes CXX_STANDARD; Lumex must not
# invent one for library TUs that select API shape via #if __cplusplus.
# Skip targets that have not already pinned a standard (tests do).
function(lumex_apply_maximum_standard_compliance target_name)
  if(NOT LUMEX_MAXIMUM_STANDARD_COMPLIANCE)
    return()
  endif()

  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    return()
  endif()

  get_target_property(_std "${target_name}" CXX_STANDARD)
  if(NOT _std)
    return()
  endif()

  get_target_property(_done "${target_name}" LUMEX_MAX_STD_CONFIGURED)
  if(_done)
    return()
  endif()

  maximum_standard_compliance_configure(
    TARGET "${target_name}"
    CXX_STANDARD "${_std}"
    WERROR OFF
    PEDANTIC_ERRORS OFF
    DEPENDENCY_WARNING_MODE RELAX_VENDOR)

  set_property(TARGET "${target_name}" PROPERTY LUMEX_MAX_STD_CONFIGURED TRUE)
endfunction()

# Changing a requested option can leave the binaries untouched (Portable
# ignores LTO). file(GENERATE) updates the timestamp only on a content change.
if(LUMEX_GENERATE_BUILD_INFO AND GBINFO_PYTHON_EXECUTABLE)
  file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/LumexLib-build-info-options.txt"
    CONTENT "${LUMEX_OPTIMIZATION_LEVEL}\n${LUMEX_ENABLE_LTO}\n")
endif()

# Per-library build info (LUMEX_GENERATE_BUILD_INFO, default ON): the
# configure step writes the context and the target properties into the build
# tree; publish_distr and the install hook write the report of each shipped
# binary (cmake/LumexBuildInfo.cmake).
function(lumex_apply_build_info target_name)
  if(NOT LUMEX_GENERATE_BUILD_INFO)
    return()
  endif()

  if(NOT TARGET "${target_name}")
    return()
  endif()

  if(NOT target_name MATCHES "^Lumex")
    return()
  endif()
  if(target_name MATCHES "Tests$" OR target_name MATCHES "Example")
    return()
  endif()

  get_target_property(_type "${target_name}" TYPE)
  if(NOT _type STREQUAL "SHARED_LIBRARY" AND NOT _type STREQUAL "STATIC_LIBRARY"
      AND NOT _type STREQUAL "MODULE_LIBRARY")
    return()
  endif()

  get_target_property(_done "${target_name}" LUMEX_BUILD_INFO_CONFIGURED)
  if(_done)
    return()
  endif()

  string(TOLOWER "${LUMEX_BUILD_INFO_FORMAT}" _lumex_bif_fmt)
  set(BUILD_INFO_FORMAT "${_lumex_bif_fmt}")
  set(GBINFO_REQUIRE_GIT_ROOT ON)

  set(_props_file
    "${CMAKE_BINARY_DIR}/${target_name}-target-properties.cmake")
  set(_cfg_out
    "${CMAKE_BINARY_DIR}/${target_name}-build-info.${_lumex_bif_fmt}")

  if(COMMAND save_target_properties)
    save_target_properties("${target_name}" "${_props_file}")
  endif()
  # Only the context at configure time: the report itself is written over the
  # finished binary (below), and a configure-time report of every library
  # would run GenerateBuildInfo.py 18 times per configure for nothing.
  # _gbinfo_write_context_json is CMakeRoutines' own step of
  # generate_build_info_file; the full call stays as the fallback.
  if(COMMAND _gbinfo_write_context_json AND GBINFO_PYTHON_EXECUTABLE)
    _gbinfo_write_context_json("${target_name}"
      "${CMAKE_BINARY_DIR}/${target_name}-build-info-context.json"
      OPTIMIZATION_LEVEL "${LUMEX_OPTIMIZATION_LEVEL}"
      ENABLE_LTO "${LUMEX_ENABLE_LTO}")
  elseif(COMMAND generate_build_info_file)
    generate_build_info_file("${target_name}" "${_cfg_out}")
  endif()

  # The report with the size, hashes and dependencies of the finished binary
  # is written over the files that ship, by publish_distr and the install
  # hook (cmake/LumexBuildInfo.cmake): a POST_BUILD added here would belong to
  # the root directory, not to the target's.

  set_property(TARGET "${target_name}" PROPERTY
    LUMEX_BUILD_INFO_CONFIGURED TRUE)
endfunction()

# The vendored libraries (GoogleTest, the third-party code of the transport
# layer) are not warned about (/W0, -w), but they are built with the same
# optimization level as the rest of the tree: the root CMakeLists.txt removed
# the level CMake puts into CMAKE_<LANG>_FLAGS_<CONFIG>, and a library without
# one would be built without optimization in Release. CXX_STDLIB DEFAULT: the
# C++ standard library of these targets is chosen where they are made
# (lumex_third_party_finish, LUMEX_CXX_STDLIB_OPTION).
function(lumex_configure_vendored_target target_name)
  get_target_property(_done "${target_name}" LUMEX_OPTIMIZATION_CONFIGURED)
  if(_done)
    return()
  endif()
  configure_optimization_level("${target_name}"
    LEVEL "${LUMEX_OPTIMIZATION_LEVEL}"
    ENABLE_LTO "${LUMEX_ENABLE_LTO}"
    DEBUG_SYMBOLS "${LUMEX_DEBUG_SYMBOLS}"
    CXX_STDLIB DEFAULT)
  set_property(TARGET "${target_name}" PROPERTY LUMEX_OPTIMIZATION_CONFIGURED TRUE)
endfunction()

function(lumex_configure_target target_name)
  if(NOT TARGET "${target_name}")
    return()
  endif()

  get_target_property(_aliased "${target_name}" ALIASED_TARGET)
  if(_aliased)
    return()
  endif()

  get_target_property(_imported "${target_name}" IMPORTED)
  if(_imported)
    return()
  endif()

  get_target_property(_type "${target_name}" TYPE)
  if(_type STREQUAL "INTERFACE_LIBRARY" OR _type STREQUAL "UTILITY")
    return()
  endif()

  # lumex_3rdparty_*: vendored third-party code (cmake/LumexThirdParty.cmake),
  # built with every warning off; it never gets WARNINGS HIGH, but it gets the
  # optimization level of the tree.
  if(target_name MATCHES "^lumex_gtest"
      OR target_name MATCHES "^lumex_3rdparty_")
    lumex_configure_vendored_target("${target_name}")
    return()
  endif()

  if(target_name MATCHES "^compile_commands"
      OR target_name STREQUAL "publish_distr"
      OR target_name STREQUAL "generate_documentation"
      OR target_name STREQUAL "lumex_copy_compile_commands")
    return()
  endif()

  get_target_property(_done "${target_name}" LUMEX_BUILD_CONFIGURED)
  if(_done)
    return()
  endif()

  # WARNINGS HIGH only. STANDARD is intentionally omitted. Test/example
  # targets mark themselves for full suppression (LUMEX_SUPPRESS_ALL_WARNINGS)
  # and get WARNINGS OFF instead, so there is no /W4 for the per-source /w to
  # override (MSVC D9025).
  get_target_property(_suppress_all "${target_name}" LUMEX_SUPPRESS_ALL_WARNINGS)
  if(_suppress_all)
    configure_compiler_flags("${target_name}" WARNINGS OFF)
  else()
    configure_compiler_flags("${target_name}" WARNINGS HIGH)
    if(LUMEX_WERROR)
      if(MSVC)
        target_compile_options("${target_name}" PRIVATE /WX)
      else()
        target_compile_options("${target_name}" PRIVATE -Werror)
      endif()
    endif()

    # Clang on Windows only. The tree spells every Windows header in all-lowercase
    # form (<windows.h>, <dbghelp.h>, <aclapi.h>, <shlwapi.h>, ...) because the
    # MinGW-w64 cross leg builds on a case-sensitive host, where that is the only
    # spelling on disk. The MSVC SDK spells them Windows.h / DbgHelp.h / AclAPI.h,
    # and clang compares the spelling in the directive with the name of the file it
    # opens. WARNINGS HIGH gives clang-cl both /W4 /WX and the GNU -Wall group, and
    # -Wall is -Weverything in the clang-cl driver, so
    # -Wnonportable-system-include-path fires and /WX turns it into an error. The
    # explicit -Wno- outranks the group in clang whatever the flag order is. cl.exe
    # has no such diagnostic and GCC never receives the flag (compiler-id guard);
    # on MinGW the spelling matches the disk, so nothing fires there either.
    if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
      target_compile_options("${target_name}" PRIVATE
        -Wno-nonportable-system-include-path)
    endif()
  endif()

  # TOOLCHAIN_RUNTIME_RPATH ON: a toolchain outside the system paths (GCC or
  # LLVM under /opt) keeps its C++ runtime outside the loader's directories;
  # without a RUNPATH the tests, examples and libraries of the build tree load
  # the older libstdc++ / libc++ of the system and stop. The parameter makes the
  # last step of the call configure_toolchain_runtime_rpath on this target,
  # after the -stdlib= choice. Build tree only (BUILD_RPATH); the install RPATH
  # of a package is not touched, and a distribution compiler adds nothing.
  configure_optimization_level("${target_name}"
    LEVEL "${LUMEX_OPTIMIZATION_LEVEL}"
    ENABLE_LTO "${LUMEX_ENABLE_LTO}"
    DEBUG_SYMBOLS "${LUMEX_DEBUG_SYMBOLS}"
    CXX_STDLIB "${LUMEX_CLANG_STDLIB}"
    TOOLCHAIN_RUNTIME_RPATH ON)

  # Remember the C++ standard library CMakeRoutines chose (-stdlib=libc++ on
  # Clang when libc++ is usable): the vendored GoogleTest libraries skip this
  # function and must be built against the same library as the tests.
  get_target_property(_lumex_opts "${target_name}" COMPILE_OPTIONS)
  if(_lumex_opts AND "-stdlib=libc++" IN_LIST _lumex_opts)
    set_property(GLOBAL PROPERTY LUMEX_CXX_STDLIB_OPTION "-stdlib=libc++")
  endif()

  # A target that calls std::filesystem sets LUMEX_USES_STD_FILESYSTEM. Before
  # GCC 9 / LLVM 9 the standard library keeps it in a separate static archive
  # (stdc++fs / c++fs); the probe uses the -stdlib= choice made just above.
  get_target_property(_lumex_uses_fs "${target_name}" LUMEX_USES_STD_FILESYSTEM)
  if(_lumex_uses_fs)
    set(_lumex_stdlib_opts "")
    if(_lumex_opts)
      foreach(_opt IN LISTS _lumex_opts)
        if(_opt MATCHES "^-stdlib=")
          list(APPEND _lumex_stdlib_opts "${_opt}")
        endif()
      endforeach()
    endif()
    link_std_filesystem("${target_name}" PRIVATE
      COMPILE_OPTIONS ${_lumex_stdlib_opts})
  endif()

  # The compiled modules of the library do not record LUMEX_SPAN_CHECKS for the
  # MSVC linker (detect_mismatch): the inline span code in them calls only
  # data () and size (), which are never checked, and a record in a prebuilt
  # module would make every program built with another value fail to link
  # (LNK2038). A consumer's own translation units keep the record. Pinned by
  # cmake.consumer_span_mismatch_guard.
  if(target_name MATCHES "^(LumexCore_|LumexApplied_|LumexXml$)")
    target_compile_definitions("${target_name}" PRIVATE
      LUMEX_SPAN_NO_MISMATCH_GUARD)
    # transport is always static, even when its dependencies are DLLs.
    # Only a static package turns off imports in LumexExport.hpp.
    if(WIN32 AND NOT LUMEX_BUILD_SHARED_LIBS AND _type STREQUAL "STATIC_LIBRARY")
      target_compile_definitions("${target_name}" PUBLIC LUMEX_STATIC)
    endif()
  endif()

  # CMakeRoutines configure_compiler_flags adds NOMINMAX only on the MSVC
  # path (clang-cl). GNU-like clang++ / g++ on Windows still see min/max
  # macros from the Windows SDK and break std::min / std::max (e.g.
  # LumexLogger). Always define both for every compiled Lumex target.
  if(WIN32)
    target_compile_definitions("${target_name}" PRIVATE
      NOMINMAX
      WIN32_LEAN_AND_MEAN)
  endif()

  # C4251: std members in dllexport classes (Logger, Timer). Pimpl is out
  # of scope; clients never need those members' layout to be exported.
  # /EHa must be the only EH model of every exceptions suite
  # (LumexExceptionsCxx<std>Tests and LumexExceptions<Dir>Cxx<std>Tests of
  # crash/, exception/, stacktrace/) so HIGH's /EHsc does not win (MSVC
  # D9025, C4535 on _set_se_translator).
  if(MSVC)
    target_compile_options("${target_name}" PRIVATE /wd4251)
    # /external:* is an MSVC cl.exe feature. clang-cl ignores
    # /external:anglebrackets and warns -Wunused-command-line-argument.
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
      target_compile_options("${target_name}" PRIVATE
        /external:W0
        /external:anglebrackets)
    endif()
    if(target_name MATCHES "^LumexExceptions([A-Z][a-z]+)?Cxx[0-9]+Tests$")
      # HIGH injects /EHsc as a target option. Replace it so /EHa is the
      # only EH model (MSVC D9025 + C4535 on _set_se_translator).
      get_target_property(_lumex_eh_opts "${target_name}" COMPILE_OPTIONS)
      if(_lumex_eh_opts)
        string(REPLACE "/EHsc" "/EHa" _lumex_eh_opts "${_lumex_eh_opts}")
        string(REPLACE "/EHs;" "/EHa;" _lumex_eh_opts "${_lumex_eh_opts}")
        set_property(TARGET "${target_name}" PROPERTY COMPILE_OPTIONS
                     "${_lumex_eh_opts}")
      endif()
      target_compile_options("${target_name}" PRIVATE /EHa)
    endif()
  endif()

  lumex_apply_sanitizers("${target_name}")
  lumex_apply_static_analysis("${target_name}")
  lumex_apply_maximum_standard_compliance("${target_name}")
  lumex_apply_build_info("${target_name}")

  # Tests and examples silence their own warnings from their own directory:
  # lumex_test_use_gtest (cmake/LumexGoogleTest.cmake) and
  # lumex_example_executable (lumex/examples/cmake/LumexExampleHelpers.cmake)
  # call CMakeRoutines `suppress_warnings_for_sources`. It cannot be called
  # from here: CMake scopes source-file properties to the directory that sets
  # them, so the call would not reach targets declared under lumex/tests or
  # lumex/examples.

  set_property(TARGET "${target_name}" PROPERTY LUMEX_BUILD_CONFIGURED TRUE)
endfunction()

function(lumex_configure_targets_in_dir dir)
  get_property(_targets DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
  foreach(_t IN LISTS _targets)
    lumex_configure_target("${_t}")
  endforeach()
  get_property(_subs DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
  foreach(_s IN LISTS _subs)
    lumex_configure_targets_in_dir("${_s}")
  endforeach()
endfunction()

# Lumex headers select code with `#if __cplusplus`; MSVC reports 199711L
# there unless /Zc:__cplusplus is on (then LUMEX_CONSTEXPR is empty and
# LumexDebug.hpp does not compile). The library's own TUs get the flag from
# CMakeRoutines, privately; this passes it on to every consumer of a module
# target, embedded or through the installed export (the conanfile.py
# components carry the same flag). Pinned by cmake.consumer_cplusplus_macro.
function(lumex_export_msvc_cplusplus_in_dir dir)
  get_property(_targets DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
  foreach(_t IN LISTS _targets)
    if(_t MATCHES "^(LumexCore_|LumexApplied_|LumexXml$)")
      target_compile_options("${_t}" INTERFACE
        "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/Zc:__cplusplus>")
    endif()
  endforeach()
  get_property(_subs DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
  foreach(_s IN LISTS _subs)
    lumex_export_msvc_cplusplus_in_dir("${_s}")
  endforeach()
endfunction()

function(lumex_configure_all_compiled_targets)
  lumex_configure_targets_in_dir("${PROJECT_SOURCE_DIR}")
  lumex_export_msvc_cplusplus_in_dir("${PROJECT_SOURCE_DIR}")

  # lumex_configure_target skips lumex_gtest_* (they already use /W0 / -w).
  # Sanitizer flags still have to land on those static libs whenever
  # LUMEX_BUILD_TESTS and any LUMEX_USE_*SAN are both on.
  foreach(_g lumex_gtest_1_12 lumex_gtest_main_1_12
             lumex_gtest_1_18 lumex_gtest_main_1_18)
    lumex_apply_sanitizers("${_g}")
  endforeach()

  # Every test links the vendored GoogleTest, so it has to use the tests' C++
  # standard library: libc++ and libstdc++ mangle std::string differently and
  # a test that mixes them does not link.
  get_property(_lumex_stdlib GLOBAL PROPERTY LUMEX_CXX_STDLIB_OPTION)
  if(_lumex_stdlib)
    foreach(_g lumex_gtest_1_12 lumex_gtest_main_1_12
               lumex_gtest_1_18 lumex_gtest_main_1_18)
      if(TARGET "${_g}")
        target_compile_options("${_g}" PRIVATE ${_lumex_stdlib})
      endif()
    endforeach()
  endif()

  # The compiled vendored third-party targets were created before the tree
  # recorded its -stdlib= choice (above, in lumex_configure_target); give them
  # the same library now. Their sanitizer flags were applied when they were
  # created (lumex_third_party_finish).
  foreach(_t lumex_3rdparty_boost_context lumex_3rdparty_hidapi)
    if(TARGET "${_t}")
      lumex_third_party_apply_stdlib("${_t}")
    endif()
  endforeach()
endfunction()
