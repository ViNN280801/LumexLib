# Root CMakeLists.txt

cmake_minimum_required(VERSION 3.16)

# Must be set before project() enables RC. clang-cl + Ninja otherwise
# uses `cmake -E cmake_llvm_rc` (clang-cl -E, then rc.exe). That wrapper
# hangs here once version .rc files are dirty: clang-cl is invoked with
# `-clang:-MD -clang:-MF` on an .rc and never finishes. LibraryVersioning
# writes .rc files that do not include windows.h, so rc.exe can compile
# them without a C preprocessor.
if(WIN32)
    set(CMAKE_RC_COMPILE_OBJECT
        "<CMAKE_RC_COMPILER> /nologo /fo<OBJECT> <SOURCE>")
endif()

# TRUE when LumexLib is the top-level project, FALSE when a parent project
# embeds it with add_subdirectory(). CMake 3.21 has PROJECT_IS_TOP_LEVEL,
# but the minimum here is 3.16, and the value is needed before project().
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(LUMEX_IS_TOP_LEVEL TRUE)
else()
    set(LUMEX_IS_TOP_LEVEL FALSE)
endif()

# Prepend, not append: an embedding parent may already have another
# CMakeRoutines checkout on CMAKE_MODULE_PATH, and every relative
# include(core/...) below must resolve to this library's own copy.
list(INSERT CMAKE_MODULE_PATH 0 "${CMAKE_CURRENT_SOURCE_DIR}/CMakeRoutines")

# Must run before project(): compiler detection has not happened yet.
# No-op on non-Windows hosts. Skips INCLUDE/LIB injection for gcc/clang++.
# clang-cl is an MSVC frontend, so the routine FATALS when vswhere /
# vcvarsall.bat are missing. LLVM-only trees already pass
# CMAKE_CXX_COMPILER; do not force a VS install on those machines.
# When embedded, the parent already ran compiler detection and owns the
# toolchain, so the routine would FATAL; skip it.
if(NOT LUMEX_IS_TOP_LEVEL)
    message(STATUS
        "MsvcVcvarsConfig: skipped (LumexLib is embedded; "
        "the parent project owns compiler selection)")
else()
    include(core/MsvcVcvarsConfig)
    if(CMAKE_HOST_WIN32)
        set(_lumex_cxx "${CMAKE_CXX_COMPILER}")
        if(NOT _lumex_cxx AND DEFINED ENV{CXX} AND NOT "$ENV{CXX}" STREQUAL "")
            set(_lumex_cxx "$ENV{CXX}")
        endif()
        set(_lumex_vswhere
            "$ENV{ProgramFiles\(x86\)}/Microsoft Visual Studio/Installer/vswhere.exe")
        if(NOT EXISTS "${_lumex_vswhere}")
            set(_lumex_vswhere
                "$ENV{ProgramFiles}/Microsoft Visual Studio/Installer/vswhere.exe")
        endif()
        set(_lumex_have_vcvars FALSE)
        if(EXISTS "${_lumex_vswhere}"
                OR MSVC_VCVARSALL
                OR MSVC_VS_INSTALLATION_PATH)
            set(_lumex_have_vcvars TRUE)
        endif()
        if(_lumex_have_vcvars OR NOT _lumex_cxx)
            configure_msvc_vcvars()
        else()
            message(STATUS
                "MsvcVcvarsConfig: skipped (no vswhere/vcvarsall; "
                "compiler already '${_lumex_cxx}')")
        endif()
        unset(_lumex_cxx)
        unset(_lumex_vswhere)
        unset(_lumex_have_vcvars)
    else()
        configure_msvc_vcvars()
    endif()
endif()

project(LumexLib
    VERSION 2.0.4.1
    LANGUAGES CXX
)
# The resource compiler only exists on Windows (version .rc files of the
# shared libraries, cmake/LibraryVersioning.cmake). Asking for RC everywhere
# made configure fail on Linux ("No CMAKE_RC_COMPILER could be found").
# Pinned by cmake.wiring_rc_windows_only.
if(WIN32)
    enable_language(RC)
endif()

if(ARCHITECTURE)
    message(STATUS "Building for target architecture: ${ARCHITECTURE}")
endif()

# --- C++ Standard ---
# Deliberately NOT setting a project-wide CMAKE_CXX_STANDARD default. A previous
# attempt to pin one globally broke base64: Decoder/Validator select which
# overload signature exists via `#if __cplusplus`, so a library .cpp compiled
# at a different standard than its tests fails to link. Several *headers*
# (LumexBit/Cast/MemRead/Ranges, ...) do require C++20 unconditionally,
# but every one of them is header-only and only ever reached from a target that already pins
# its own standard explicitly (test executables via `lumex_test_use_gtest(<tgt> CXX_STANDARD N)`).
# Several older modules (e.g. base64's Decoder/Validator) instead use `#if __cplusplus` to
# select which overload SIGNATURE is declared/defined at all - not just to gate extra
# C++17/20-only additions - so their library .cpp files must keep compiling at whatever
# standard the consuming test target expects (historically the toolchain's own bare default),
# or the two sides disagree on the declared API shape and fail to link.
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# --- Options ---
include(cmake/LumexOptions.cmake)
include(cmake/LumexModules.cmake)
include(cmake/LumexInstallSources.cmake)
# lumex_protocol_generate: the C++ table of a protocol from a JSON or XML
# description (Scripts/ProtocolTools); available to this project, to the ones
# that embed it, and (installed) through find_package (LumexLib).
set(LUMEX_PROTOCOL_TOOLS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Scripts/ProtocolTools")
set(LUMEX_PROTOCOL_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
include(cmake/LumexProtocolGenerate.cmake)
include(cmake/LumexNlohmannJson.cmake)
# Third-party code of the transport layer: the files only define
# lumex_setup_asio / lumex_setup_boost_context / lumex_setup_hidapi; no target
# exists until a module (or a consumer) calls them.
include(cmake/LumexThirdParty.cmake)
include(cmake/LumexAsio.cmake)
include(cmake/LumexBoostContext.cmake)
include(cmake/LumexHidapi.cmake)
lumex_check_module_dependencies()

string(TOUPPER "${LUMEX_OPTIMIZATION_LEVEL}" _LUMEX_OPTIMIZATION_LEVEL)
if(_LUMEX_OPTIMIZATION_LEVEL STREQUAL "MAXIMUM")
    message(FATAL_ERROR
        "LUMEX_OPTIMIZATION_LEVEL=Maximum enables /fp:fast and -ffast-math. "
        "Lumex IEEE APIs (IsNanInf, CheckedNarrowCast, stringify inf/nan) require IEEE 754. "
        "Use Portable (default), Standard, Aggressive, or MinSize.")
endif()

if(LUMEX_BUILD_SHARED_LIBS)
    set(BUILD_SHARED_LIBS ON)
    message(STATUS "Building as shared libraries")
else()
    # On Windows the package and its consumers must agree on DLL imports
    # even when an embedding project sets BUILD_SHARED_LIBS to ON.
    if(WIN32)
        set(BUILD_SHARED_LIBS OFF)
    endif()
    message(STATUS "Building as static libraries")
endif()

if(BUILD_SHARED_LIBS OR (CMAKE_POSITION_INDEPENDENT_CODE AND NOT WIN32))
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

# Per-target flags come from CMakeRoutines (cmake/LumexBuild.cmake).
# Do not re-enable global IPO: Portable forbids LTO.
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELWITHDEBINFO OFF)

include(cmake/LumexBuild.cmake)

# CMake's own optimization level (-O3 for GCC and Clang, /O2 for MSVC, in
# CMAKE_CXX_FLAGS_RELEASE and the other configurations) would stand in front of
# the level configure_optimization_level gives every target, so a command line
# carried two. The level of the tree is the only one: LUMEX_OPTIMIZATION_LEVEL,
# also for the vendored libraries (lumex_configure_vendored_target). Before the
# first add_subdirectory: a subdirectory is given the variables when it is added.
strip_default_optimization_flags()

# LumexLib-build-info.json needs a Python 3.8 interpreter (GenerateBuildInfo.py):
# with an older one, or none, the one report for all the libraries is not
# written and cmake.build_info_report cannot pass. Say so here, once.
if(LUMEX_GENERATE_BUILD_INFO)
    include(cmake/LumexBuildInfo.cmake)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    lumex_build_info_python_problem(_lumex_build_info_problem
        "${Python3_Interpreter_FOUND}" "${Python3_VERSION}")
    if(_lumex_build_info_problem)
        message(WARNING
            "LumexLib: LumexLib-build-info.json will not be written: "
            "${_lumex_build_info_problem} (it needs Python 3.8 or newer; "
            "pass -DPython3_EXECUTABLE=<python 3.8+>, or set "
            "LUMEX_GENERATE_BUILD_INFO=OFF to skip the report).")
    endif()
endif()

# RULE_LAUNCH_* must be set before targets compile (Ninja/Makefiles).
configure_build_timing(ENABLE ${LUMEX_BUILD_TIMING})

if(WIN32)
    configure_windows_version(VERSION TENELEVEN)
endif()

# Intended default when the user did not pass -DCMAKE_BUILD_TYPE.
# On CMake 4.x this check often does nothing: project() (above) already
# initializes CMAKE_BUILD_TYPE from the toolchain, commonly Debug for
# MSVC-like compilers. Pass -DCMAKE_BUILD_TYPE=Release explicitly for a
# Release tree. Do not move this block before project() without a
# deliberate decision - that would change the implicit default.
# Embedded: the build type belongs to the parent; never FORCE its cache.
if(LUMEX_IS_TOP_LEVEL AND NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    message(STATUS "Setting build type to 'Release' as none was specified.")
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Choose the type of build." FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "RelWithDebInfo" "MinSizeRel")
endif()

message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ Compiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "Target architecture: ${CMAKE_SYSTEM_PROCESSOR}")
message(STATUS "Optimization level: ${LUMEX_OPTIMIZATION_LEVEL}")
message(STATUS
    "Sanitizers: ASAN=${LUMEX_USE_ASAN} UBSAN=${LUMEX_USE_UBSAN} TSAN=${LUMEX_USE_TSAN}")
message(STATUS
    "Static analysis: CLANG_TIDY=${LUMEX_USE_CLANG_TIDY} CPPCHECK=${LUMEX_USE_CPPCHECK} "
    "PROFILE=${LUMEX_STATIC_ANALYSIS_PROFILE}")
message(STATUS
    "Maximum standard compliance: ${LUMEX_MAXIMUM_STANDARD_COMPLIANCE}")
message(STATUS
    "Warnings as errors: ${LUMEX_WERROR}")
message(STATUS
    "Build timing: ${LUMEX_BUILD_TIMING}")
message(STATUS
    "Generate build info: ${LUMEX_GENERATE_BUILD_INFO} "
    "(format=${LUMEX_BUILD_INFO_FORMAT})")
lumex_warn_sanitizers_without_debug_info()

# clang-cl + ASan rejects the debug CRT (invalid argument '-MDd' not allowed
# with '-fsanitize=address'). Must run before any add_subdirectory so every
# target inherits the forced release CRT; see cmake/LumexSanitizerBuildType.cmake.
lumex_apply_asan_runtime_library()

if(UNIX AND NOT APPLE)
    add_compile_definitions(_GNU_SOURCE)
elseif(APPLE)
    add_compile_options(-fno-common)
endif()

# ---------------------------------------------------------------------------
# Unified output directories - ensures *.dll sit next to the executables
# ---------------------------------------------------------------------------
set(LUMEX_BIN_DIR ${CMAKE_BINARY_DIR}/bin)
set(LUMEX_LIB_DIR ${CMAKE_BINARY_DIR}/lib)

if(CMAKE_CONFIGURATION_TYPES)
    foreach(CONF ${CMAKE_CONFIGURATION_TYPES})
        string(TOUPPER ${CONF} CONF_UPPER)
        set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${CONF_UPPER} ${LUMEX_BIN_DIR}/${CONF})
        set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${CONF_UPPER} ${LUMEX_BIN_DIR}/${CONF})
        set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${CONF_UPPER} ${LUMEX_LIB_DIR}/${CONF})
    endforeach()
else()
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${LUMEX_BIN_DIR})
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${LUMEX_BIN_DIR})
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${LUMEX_LIB_DIR})
endif()

include(cmake/LumexLibraryVersioning.cmake)

# CMakeRoutines' symlink target is not ALL. clangd reads the repo-root copy.
# Visual Studio / Xcode never write compile_commands.json, so copy via a
# script that no-ops when the source is missing (copy_if_different would
# fail ALL and abort MSBuild).
# Embedded: CMAKE_EXPORT_COMPILE_COMMANDS is a cache entry of the whole
# tree (the routine FORCEs it), and the copy would drop the parent's
# database into this submodule's source tree; leave both to the parent.
# The variable is read when a target is created, so this call has to
# precede add_subdirectory(lumex). A later call leaves EXPORT_COMPILE_COMMANDS
# off on every library target of a fresh tree.
if(LUMEX_IS_TOP_LEVEL)
    configure_compile_commands(ENABLE ON CREATE_SYMLINK OFF)
    add_custom_target(lumex_copy_compile_commands ALL
        COMMAND ${CMAKE_COMMAND}
                -DSOURCE=${CMAKE_BINARY_DIR}/compile_commands.json
                -DDEST=${PROJECT_SOURCE_DIR}/compile_commands.json
                -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/CopyCompileCommandsIfPresent.cmake
        COMMENT "Copying compile_commands.json to the repo root for clangd (if present)"
        VERBATIM
    )
endif()

# The install rules of the modules read CMAKE_INSTALL_BINDIR, _LIBDIR and
# _INCLUDEDIR when their directory is processed, so GNUInstallDirs comes first.
# Behind add_subdirectory, a configure that gave only -DCMAKE_INSTALL_LIBDIR
# (create_release.sh does) left BINDIR empty and CMake dropped the RUNTIME
# (DLL) rule of every shared library.
include(GNUInstallDirs)

# Utility and logger expose Threads in their public link interfaces.
# Import it here so the build report can also inspect its compile options.
lumex_effective_on(_lumex_utility_on LUMEX_BUILD_UTILITY)
lumex_effective_on(_lumex_logger_on LUMEX_BUILD_LOGGER)
if((_lumex_utility_on OR _lumex_logger_on) AND NOT TARGET Threads::Threads)
    find_package(Threads REQUIRED)
endif()

add_subdirectory(lumex)

if(LUMEX_BUILD_XML)
    message(STATUS "Building with Xml enabled")
endif()

include(CMakePackageConfigHelpers)

set(LUMEX_PAIRED_BENCHMARKS "")
if(LUMEX_BUILD_CORE AND (LUMEX_BUILD_BENCHMARKS OR (LUMEX_INSTALL AND LUMEX_INSTALL_BENCHMARKS)))
    lumex_select_paired_benchmarks(LUMEX_PAIRED_BENCHMARKS)
endif()

# LUMEX_INSTALL (cmake/LumexOptions.cmake) defaults to ON only when LumexLib
# is the top-level project; module CMakeLists.txt files use the same guard.
if(LUMEX_INSTALL)
    lumex_install_export_if_any(LumexCoreTargets LumexCoreTargets.cmake
        LumexCore_atomic
        LumexCore_base64
        LumexCore_circular_buffer
        LumexCore_contracts
        LumexCore_crc
        LumexCore_environment
        LumexCore_exceptions
        LumexCore_expected
        LumexCore_filesystem
        LumexCore_fmt
        LumexCore_framing
        LumexCore_protocol
        LumexCore_hazard_pointer
        LumexCore_interprocess
        LumexCore_number_generator
        LumexCore_math
        LumexCore_optional
        LumexCore_reflection
        LumexCore_smart_ptr
        LumexCore_span
        LumexCore_string
        LumexCore_string_view
        LumexCore_temporary
        LumexCore_time
        LumexCore_unicode
        LumexCore_units
        LumexCore_utility
    )

    lumex_install_export_if_any(LumexAppliedTargets LumexAppliedTargets.cmake
        LumexApplied_hardware
        LumexApplied_json
        LumexApplied_logger
        LumexApplied_logging
        LumexApplied_resource_monitor
        LumexApplied_serial
        LumexApplied_settings
        LumexApplied_transport
    )

    lumex_install_export_if_any(LumexXmlTargets LumexXmlTargets.cmake
        LumexXml
    )

    # The developer files of every library go to dev/: the import .lib, the
    # .exp and the PDB (MSVC, cl.exe and clang-cl) or the .debug split out of
    # the release binary (GCC/Clang on ELF). cmake/LumexModules.cmake.
    lumex_install_dev_artifacts()

    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/LumexLibConfigVersion.cmake"
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY AnyNewerVersion
    )

    # The generator of the protocol tables (Scripts/ProtocolTools) and the CMake
    # function that runs it, lumex_protocol_generate, which the package config
    # includes; the config knows where the script and the headers are.
    set(LUMEX_PROTOCOL_INSTALL_TOOLS_DIR "${CMAKE_INSTALL_FULL_DATADIR}/lumex/tools")
    set(LUMEX_PROTOCOL_INSTALL_INCLUDE_DIR "${CMAKE_INSTALL_PREFIX}/include")
    configure_package_config_file(
        "cmake/LumexLibConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/LumexLibConfig.cmake"
        INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/LumexLib"
        PATH_VARS LUMEX_PROTOCOL_INSTALL_TOOLS_DIR LUMEX_PROTOCOL_INSTALL_INCLUDE_DIR
    )
    install(
        FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/Scripts/ProtocolTools/lumex_protocol_gen.py"
        "${CMAKE_CURRENT_SOURCE_DIR}/Scripts/ProtocolTools/lumex-protocol-1.schema.json"
        "${CMAKE_CURRENT_SOURCE_DIR}/Scripts/ProtocolTools/lumex-protocol-1.xsd"
        DESTINATION ${CMAKE_INSTALL_DATADIR}/lumex/tools
        PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE
                    WORLD_READ WORLD_EXECUTE
    )
    install(
        FILES "${CMAKE_CURRENT_SOURCE_DIR}/cmake/LumexProtocolGenerate.cmake"
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/LumexLib
    )

    install(
        FILES
        "${CMAKE_CURRENT_BINARY_DIR}/LumexLibConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/LumexLibConfigVersion.cmake"
        DESTINATION
        ${CMAKE_INSTALL_LIBDIR}/cmake/LumexLib
    )

    # Collect again on every install, including CPack and Conan staging.
    install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/LumexLicenses.cmake")
    install(DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/LumexLicenses/"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/${PROJECT_NAME}")

    # The optional parts of the package, as sources under share/ (user,
    # 2026-11-05): share/examples and share/benchmarks, one directory per
    # module, each a project that builds against the installed package. The
    # documentation (share/doc) is installed with its generator below.
    if(LUMEX_INSTALL_EXAMPLES)
        lumex_install_example_sources()
    endif()
    if(LUMEX_INSTALL_BENCHMARKS)
        lumex_install_benchmark_sources()
    endif()

    # The compiler runtime the libraries link against goes next to them in the
    # installed bin/ (Windows): the package runs on a machine that never
    # installed the MSVC redistributable, as <platform>/Distr<Config> already
    # does through publish_distr. Registered last on purpose - the hook walks
    # the INSTALLED DLLs (cmake/InstallBinRuntime.cmake).
    if(WIN32)
        install(SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/cmake/InstallBinRuntime.cmake")
    endif()

    # LumexLib-build-info.json at the root of the installed tree: one build
    # report for all the installed libraries (cmake/InstallBuildInfo.cmake).
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(LUMEX_GENERATE_BUILD_INFO)
        install(CODE "
            set(LUMEX_BUILD_INFO_UTILS_DIR \"${CMAKE_CURRENT_SOURCE_DIR}/CMakeRoutines/utils\")
            set(LUMEX_BUILD_INFO_SOURCE_DIR \"${CMAKE_CURRENT_SOURCE_DIR}\")
            set(LUMEX_BUILD_INFO_BINARY_DIR \"${CMAKE_BINARY_DIR}\")
            set(LUMEX_BUILD_INFO_PYTHON \"${Python3_EXECUTABLE}\")
        ")
        install(SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/cmake/InstallBuildInfo.cmake")
    endif()

    # LumexLib-source-revision.rev at the root of the installed tree: the
    # commits it was built from and the symbol keys of the installed libraries
    # (cmake/InstallSourceRevision.cmake). After the runtime hook, so the
    # listing covers every DLL that ships.
    install(CODE "
        set(LUMEX_SOURCE_REVISION_PYTHON \"${Python3_EXECUTABLE}\")
        set(LUMEX_SOURCE_REVISION_SOURCE_DIR \"${CMAKE_CURRENT_SOURCE_DIR}\")
    ")
    install(SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/cmake/InstallSourceRevision.cmake")
endif()

# ==============================================================================
# DOCUMENTATION
# ==============================================================================
if(LUMEX_BUILD_DOCUMENTATION AND LUMEX_DOCUMENTATION_PREBUILT_DIR)
    # A finished tree: the release script generates the documentation once and
    # every build of its matrix installs that tree. No Doxygen here.
    message(STATUS "Building with documentation enabled (a finished tree)")
    if(NOT EXISTS "${LUMEX_DOCUMENTATION_PREBUILT_DIR}/html/index.html")
        message(FATAL_ERROR
            "LUMEX_DOCUMENTATION_PREBUILT_DIR=${LUMEX_DOCUMENTATION_PREBUILT_DIR} "
            "has no html/index.html")
    endif()
    set(DOXYGEN_OUTPUT_DIR "${LUMEX_DOCUMENTATION_PREBUILT_DIR}")
elseif(LUMEX_BUILD_DOCUMENTATION)
    message(STATUS "Building with documentation enabled")
    find_program(DOXYGEN_EXECUTABLE NAMES doxygen)

    if(NOT DOXYGEN_EXECUTABLE)
        message(FATAL_ERROR "Doxygen executable not found! Please install Doxygen or ensure it's in your PATH.")
    endif()

    # The Markdown filter adapts repository links and image paths to the
    # offline manual. The C++ filter rewrites raw string literals because
    # Doxygen 1.8 can miss declarations that follow them.
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        set(LUMEX_DOXYGEN_MARKDOWN_FILTER
            "${Python3_EXECUTABLE} ${LumexLib_SOURCE_DIR}/Scripts/Doxygen/markdown_image_filter.py")
        set(LUMEX_DOXYGEN_CPP_FILTER
            "${Python3_EXECUTABLE} ${LumexLib_SOURCE_DIR}/Scripts/Doxygen/cpp_raw_string_filter.py")
    else()
        set(LUMEX_DOXYGEN_MARKDOWN_FILTER "")
        set(LUMEX_DOXYGEN_CPP_FILTER "")
        message(WARNING "Python 3 was not found. Doxygen will run without input filters. "
                        "Images and declarations after raw strings may be missing. "
                        "Links to sections, examples and source files may be broken. "
                        "Install Python 3 and reconfigure for the complete manual.")
    endif()

    # The module umbrellas (lumex/core/atomic/LumexAtomic, ...) have no file
    # extension, so no FILE_PATTERNS entry of the Doxyfile reaches them.
    # Doxyfile.in lists them in INPUT through LUMEX_DOXYGEN_UMBRELLAS, one
    # source-relative path per line (Doxygen runs in the source directory).
    # The list is taken at configure time; a new umbrella comes with a new
    # module directory, whose add_subdirectory reruns the configure.
    file(GLOB_RECURSE _lumex_doxygen_candidates
        LIST_DIRECTORIES false
        RELATIVE "${LumexLib_SOURCE_DIR}"
        "${LumexLib_SOURCE_DIR}/lumex/*")
    list(SORT _lumex_doxygen_candidates)
    set(LUMEX_DOXYGEN_UMBRELLAS "")
    foreach(_lumex_doxygen_file IN LISTS _lumex_doxygen_candidates)
        get_filename_component(_lumex_doxygen_name "${_lumex_doxygen_file}" NAME)
        if(_lumex_doxygen_file MATCHES "^lumex/(tests|examples)/"
           OR _lumex_doxygen_name MATCHES "\\.")
            continue()
        endif()
        if(LUMEX_DOXYGEN_UMBRELLAS)
            string(APPEND LUMEX_DOXYGEN_UMBRELLAS " \\\n                         ")
        endif()
        string(APPEND LUMEX_DOXYGEN_UMBRELLAS "\"${_lumex_doxygen_file}\"")
    endforeach()

    # The output goes to the build tree (html/ below it), never into the
    # checkout: a release build must not touch the files of the repository.
    # compile.py --documentation names the docs/ of the checkout instead.
    if(LUMEX_DOCUMENTATION_OUTPUT_DIR)
        set(DOXYGEN_OUTPUT_DIR "${LUMEX_DOCUMENTATION_OUTPUT_DIR}")
    else()
        set(DOXYGEN_OUTPUT_DIR "${CMAKE_BINARY_DIR}/doc")
    endif()
    set(LUMEX_DOXYGEN_OUTPUT_DIRECTORY "${DOXYGEN_OUTPUT_DIR}")

    # Configure the Doxyfile from its template with the project version, the
    # filters, the umbrella list and the output directory.
    set(DOXYFILE_IN "${LumexLib_SOURCE_DIR}/Doxyfile.in")
    set(DOXYFILE_OUT "${CMAKE_BINARY_DIR}/Doxyfile")

    configure_file(
        ${DOXYFILE_IN}
        ${DOXYFILE_OUT}
        @ONLY
    )

    set(DOXYFILE_PATH "${DOXYFILE_OUT}")

    add_custom_command(
        OUTPUT "${DOXYGEN_OUTPUT_DIR}/html/index.html"
        COMMAND ${DOXYGEN_EXECUTABLE} ${DOXYFILE_PATH}
        WORKING_DIRECTORY "${LumexLib_SOURCE_DIR}"
        DEPENDS ${DOXYFILE_OUT}
        COMMENT "Generating Doxygen documentation (version: ${PROJECT_VERSION})"
        VERBATIM
    )

    add_custom_target(generate_documentation ALL
        DEPENDS "${DOXYGEN_OUTPUT_DIR}/html/index.html"
        COMMENT "Doxygen documentation generated"
    )
endif()

if(LUMEX_INSTALL OR LUMEX_IS_TOP_LEVEL)
    # The license inputs depend on the modules and the chosen Doxygen output.
    lumex_configure_licenses()
endif()

if(LUMEX_BUILD_DOCUMENTATION AND LUMEX_INSTALL)
    # share/doc, under the version directory the prefix already is
    # (/opt/LumexLib/<version>_<compiler>): the documentation of a package is
    # share/doc/html/index.html. The target generate_documentation (part of
    # ALL) has to have run: the install does not generate.
    install(CODE "
        if(NOT EXISTS \"${DOXYGEN_OUTPUT_DIR}/html/index.html\")
            message(FATAL_ERROR
                \"The documentation was not generated: build the target \"
                \"generate_documentation before cmake --install \"
                \"(${DOXYGEN_OUTPUT_DIR}/html/index.html is missing).\")
        endif()
    ")
    install(DIRECTORY "${DOXYGEN_OUTPUT_DIR}/html/"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/html"
        PATTERN "*.map" EXCLUDE
        PATTERN "*.md5" EXCLUDE
        PATTERN "*.tag" EXCLUDE
        PATTERN "*.bak" EXCLUDE
    )
endif()

# ==============================================================================
# EXAMPLES / TESTING
# ==============================================================================
# enable_testing() must precede add_test() in lumex/examples. Tests ON also
# compiles and registers every example executable (exit 0) so the samples
# cannot drift from the public API.
if(LUMEX_BUILD_TESTS)
    enable_testing()
endif()

if(LUMEX_BUILD_EXAMPLES OR LUMEX_BUILD_TESTS)
    message(STATUS "Building examples (LUMEX_BUILD_EXAMPLES=${LUMEX_BUILD_EXAMPLES}, LUMEX_BUILD_TESTS=${LUMEX_BUILD_TESTS})")
    add_subdirectory(lumex/examples)
endif()

if(LUMEX_BUILD_TESTS)
    message(STATUS "Building with tests enabled")
    add_subdirectory(lumex/tests)
endif()

if(LUMEX_BUILD_BENCHMARKS AND LUMEX_BUILD_CORE AND LUMEX_BUILD_FMT)
    message(STATUS "Building benchmarks (benchmarks/fmt)")
    add_subdirectory(benchmarks/fmt)
endif()

if(LUMEX_BUILD_BENCHMARKS AND LUMEX_BUILD_CORE AND LUMEX_BUILD_ATOMIC)
    message(STATUS "Building benchmarks (benchmarks/atomic)")
    add_subdirectory(benchmarks/atomic)
endif()

if(LUMEX_BUILD_BENCHMARKS)
    foreach(_paired_module IN LISTS LUMEX_PAIRED_BENCHMARKS)
        add_subdirectory("benchmarks/${_paired_module}")
    endforeach()
endif()

if(LUMEX_BUILD_BENCHMARKS AND LUMEX_BUILD_CORE AND LUMEX_BUILD_SPAN)
    message(STATUS "Building benchmarks (benchmarks/span)")
    add_subdirectory(benchmarks/span)
endif()

if(LUMEX_BUILD_BENCHMARKS AND LUMEX_BUILD_CORE AND LUMEX_BUILD_HAZARD_POINTER)
    message(STATUS "Building benchmarks (benchmarks/hazard_pointer)")
    add_subdirectory(benchmarks/hazard_pointer)
endif()

if(LUMEX_BUILD_BENCHMARKS AND LUMEX_BUILD_CORE AND LUMEX_BUILD_EXPECTED)
    message(STATUS "Building benchmarks (benchmarks/expected)")
    add_subdirectory(benchmarks/expected)
endif()

if(LUMEX_BUILD_BENCHMARKS AND LUMEX_BUILD_CORE AND LUMEX_BUILD_OPTIONAL)
    message(STATUS "Building benchmarks (benchmarks/optional)")
    add_subdirectory(benchmarks/optional)
endif()

if(LUMEX_BUILD_BENCHMARKS AND LUMEX_BUILD_CORE AND LUMEX_BUILD_STRING_VIEW)
    message(STATUS "Building benchmarks (benchmarks/string_view)")
    add_subdirectory(benchmarks/string_view)
endif()

if(LUMEX_BUILD_BENCHMARKS AND LUMEX_BUILD_CORE AND LUMEX_BUILD_CIRCULAR_BUFFER)
    message(STATUS "Building benchmarks (benchmarks/circular_buffer)")
    add_subdirectory(benchmarks/circular_buffer)
endif()

# The transport benchmarks need the dialogue engine and the testing doubles of
# the transport (its simulator), which the transport builds when the protocol
# and framing modules are on.
lumex_effective_on(_bench_transport_on LUMEX_BUILD_TRANSPORT)
lumex_effective_on(_bench_protocol_on LUMEX_BUILD_PROTOCOL)
lumex_effective_on(_bench_framing_on LUMEX_BUILD_FRAMING)
if(LUMEX_BUILD_BENCHMARKS AND _bench_transport_on AND _bench_protocol_on
   AND _bench_framing_on AND LUMEX_TRANSPORT_WITH_TESTING)
    message(STATUS "Building benchmarks (benchmarks/transport)")
    add_subdirectory(benchmarks/transport)
endif()

# Shared libs (not test/example binaries) -> <platform>/Distr<Config>.
# Tests are registered with CTest; the programmer runs ctest explicitly.
# Embedded: Distr lives in this library's source tree, and the parent
# decides where Lumex runtime files go, so do not publish there.
if(LUMEX_IS_TOP_LEVEL)
    lumex_add_publish_distr_target()
endif()

# After every add_subdirectory: per-target CompilerFlags + OptimizationLevel
# (+ CMakeRoutines sanitizers when any LUMEX_USE_*SAN is ON, including tests
# and vendored gtest).
lumex_configure_all_compiled_targets()
print_build_info()

# ==============================================================================
# PACKAGING (CPack)
# ==============================================================================
# compile.py -i/--setup-installer builds Release and then runs
# `cpack -G <NSIS|TGZ>` in the build directory; create_release.ps1 drives that
# for its `exe` format and copies the installer into release/. The NSIS
# installer carries the install tree (bin/, include/, share/) and installs per
# machine into <Program Files>/LumexLib/<version>; the release script overrides
# CPACK_PACKAGE_INSTALL_DIRECTORY with LumexLib/<version>_<compiler> so builds
# of several compilers sit side by side, like /opt/LumexLib/<version>_<compiler>
# on Linux, and gives the uninstall entry the same compiler suffix. A plain
# `cpack` run by hand keeps the version-only directory.
if(LUMEX_IS_TOP_LEVEL AND LUMEX_INSTALL)
    set(CPACK_PACKAGE_NAME "LumexLib")
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
    set(CPACK_PACKAGE_VENDOR "Lumex Ltd.")
    set(CPACK_PACKAGE_CONTACT "vladislav.semykin@gmail.com")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "LumexLib C++ utility library ${PROJECT_VERSION}")
    set(CPACK_PACKAGE_FILE_NAME "LumexLib-${PROJECT_VERSION}-win")
    set(CPACK_PACKAGE_INSTALL_DIRECTORY "LumexLib/${PROJECT_VERSION}"
        CACHE STRING "Installation directory (the release script adds the compiler suffix)")
    set(CPACK_PACKAGE_INSTALL_REGISTRY_KEY "LumexLib ${PROJECT_VERSION}"
        CACHE STRING "Add/Remove and vendor registry key of the installer")
    set(CPACK_NSIS_DISPLAY_NAME "LumexLib ${PROJECT_VERSION}"
        CACHE STRING "Name shown in Add/Remove Programs")
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
    if(WIN32)
        set(CPACK_GENERATOR "NSIS")
    else()
        set(CPACK_GENERATOR "TGZ")
    endif()
    include(CPack)
endif()

