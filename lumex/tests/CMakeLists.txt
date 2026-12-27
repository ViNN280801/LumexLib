# lumex/tests/CMakeLists.txt

# CMake-file tests do not need GoogleTest. Register them even when every
# library group is OFF so -DLUMEX_BUILD_TESTS=ON still has a suite.
add_subdirectory(cmake)

# The scripts of the package (Scripts/ProtocolTools): Python tests.
add_subdirectory(scripts)

# Include order of every source under lumex/ (quality-gates section 7). The
# checker runs on Python 3.7 and later; without an interpreter the test is
# not registered.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME lint.include_order
        COMMAND ${Python3_EXECUTABLE}
            ${LumexLib_SOURCE_DIR}/Scripts/CodeTools/check_include_order.py
            --check --dir ${LumexLib_SOURCE_DIR}/lumex
    )
    set_tests_properties(lint.include_order PROPERTIES LABELS "lint")
else()
    message(STATUS "Skipping lint.include_order: no Python 3 interpreter")
endif()

# Every public header and module umbrella under lumex/ has a Doxygen @file
# block: without one Doxygen documents none of the file's free functions,
# macros or typedefs. Same Python 3.7+ interpreter as the include order.
if(Python3_Interpreter_FOUND)
    add_test(NAME lint.file_blocks
        COMMAND ${Python3_EXECUTABLE}
            ${LumexLib_SOURCE_DIR}/Scripts/CodeTools/check_file_blocks.py
            --check --dir ${LumexLib_SOURCE_DIR}/lumex
    )
    set_tests_properties(lint.file_blocks PROPERTIES LABELS "lint")
else()
    message(STATUS "Skipping lint.file_blocks: no Python 3 interpreter")
endif()

# No public header under lumex/ writes `using namespace` at file scope:
# there the directive puts the names of the library into the global
# namespace of every consumer. Same Python 3.7+ interpreter as above.
if(Python3_Interpreter_FOUND)
    add_test(NAME lint.header_using_directives
        COMMAND ${Python3_EXECUTABLE}
            ${LumexLib_SOURCE_DIR}/Scripts/CodeTools/check_header_using.py
            --check --dir ${LumexLib_SOURCE_DIR}/lumex
    )
    set_tests_properties(lint.header_using_directives PROPERTIES
        LABELS "lint")
else()
    message(STATUS
        "Skipping lint.header_using_directives: no Python 3 interpreter")
endif()

# No C-style `typedef` in lumex/ or benchmarks/: aliases are `using name =
# type;` and alias templates (macro bodies, Windows-only branches and the
# code blocks of Markdown files included). Files that must compile as C are
# on the checker's exception list. Same Python 3.7+ interpreter as above.
if(Python3_Interpreter_FOUND)
    add_test(NAME lint.no_typedef
        COMMAND ${Python3_EXECUTABLE}
            ${LumexLib_SOURCE_DIR}/Scripts/CodeTools/check_no_typedef.py
            --check --dir ${LumexLib_SOURCE_DIR}/lumex
            --dir ${LumexLib_SOURCE_DIR}/benchmarks
    )
    set_tests_properties(lint.no_typedef PROPERTIES LABELS "lint")
else()
    message(STATUS "Skipping lint.no_typedef: no Python 3 interpreter")
endif()

# No constructor or destructor under lumex/ spells `constexpr` by hand (or with
# LUMEX_CONSTEXPR, the macro of a function): LUMEX_CONSTEXPR_CTOR,
# LUMEX_CONSTEXPR_DTOR and the DEFAULTED and VIRTUAL forms of
# lumex/core/utility/macros/LumexKeywords.hpp say per standard where the
# specifier may stand. An immediate constructor uses LUMEX_CONSTEVAL.
if(Python3_Interpreter_FOUND)
    add_test(NAME lint.constexpr_special_members
        COMMAND ${Python3_EXECUTABLE}
            ${LumexLib_SOURCE_DIR}/Scripts/CodeTools/check_constexpr_special_members.py
            --check --dir ${LumexLib_SOURCE_DIR}/lumex
    )
    set_tests_properties(lint.constexpr_special_members PROPERTIES
        LABELS "lint")
else()
    message(STATUS
        "Skipping lint.constexpr_special_members: no Python 3 interpreter")
endif()

# The counted macros of the table DSL (lumex/core/protocol/dsl/
# LumexProtocolPreprocessor.hpp) are generated: the header is what
# Scripts/CodeTools/protocol_preprocessor.py writes, and every macro in it
# that forwards __VA_ARGS__ does so inside LUMEX_PROTOCOL_PP_EXPAND (the
# traditional preprocessor of cl.exe).
if(Python3_Interpreter_FOUND)
    add_test(NAME lint.protocol_preprocessor
        COMMAND ${Python3_EXECUTABLE}
            ${LumexLib_SOURCE_DIR}/Scripts/CodeTools/protocol_preprocessor.py
            --check --header
            ${LumexLib_SOURCE_DIR}/lumex/core/protocol/dsl/LumexProtocolPreprocessor.hpp
    )
    set_tests_properties(lint.protocol_preprocessor PROPERTIES LABELS "lint")
else()
    message(STATUS
        "Skipping lint.protocol_preprocessor: no Python 3 interpreter")
endif()

# No `#pragma warning` or `#pragma comment` outside _MSC_VER: GCC and MinGW
# report them as unknown pragmas, which stops a -Werror build. Same Python
# 3.7+ interpreter as above.
if(Python3_Interpreter_FOUND)
    add_test(NAME lint.msvc_pragmas
        COMMAND ${Python3_EXECUTABLE}
            ${LumexLib_SOURCE_DIR}/Scripts/CodeTools/check_msvc_pragmas.py
            --check --dir ${LumexLib_SOURCE_DIR}/lumex
    )
    set_tests_properties(lint.msvc_pragmas PROPERTIES LABELS "lint")
else()
    message(STATUS "Skipping lint.msvc_pragmas: no Python 3 interpreter")
endif()

# A standard header newer than C++11 (<optional>, <compare>, <expected>, ...)
# is included only under a guard on its standard: below it the MSVC STL prints
# STL4038 through #pragma message, which /WX does not stop.
if(Python3_Interpreter_FOUND)
    add_test(NAME lint.std_header_guards
        COMMAND ${Python3_EXECUTABLE}
            ${LumexLib_SOURCE_DIR}/Scripts/CodeTools/check_std_header_guards.py
            --check --dir ${LumexLib_SOURCE_DIR}/lumex
    )
    set_tests_properties(lint.std_header_guards PROPERTIES LABELS "lint")
else()
    message(STATUS "Skipping lint.std_header_guards: no Python 3 interpreter")
endif()

# Every public source file under lumex/ starts with the MIT notice in a plain
# /* comment: a Doxygen /** comment would copy the license onto every page.
if(Python3_Interpreter_FOUND)
    add_test(NAME lint.license_headers
        COMMAND ${Python3_EXECUTABLE}
            ${LumexLib_SOURCE_DIR}/Scripts/CodeTools/check_license_headers.py
            --check --dir ${LumexLib_SOURCE_DIR}/lumex
    )
    set_tests_properties(lint.license_headers PROPERTIES LABELS "lint")
else()
    message(STATUS "Skipping lint.license_headers: no Python 3 interpreter")
endif()

# Every public header under lumex/ compiles on its own: a translation unit with
# the single #include of it, at C++11, with the compiler and the C++ flags of
# this build (the C++ standard library too: -stdlib= of the vendored GoogleTest
# target is the one the Lumex targets use). A header that fails alone relies on
# a neighbour to have included something first. Four parallel compiles; about
# 10 seconds on GCC 13.2. Exit code 77 (cl or clang-cl outside a developer
# shell) is reported as skipped.
if(Python3_Interpreter_FOUND)
    add_test(NAME lint.headers_standalone
        COMMAND ${Python3_EXECUTABLE}
            ${LumexLib_SOURCE_DIR}/Scripts/CodeTools/check_headers_standalone.py
            --check --dir ${LumexLib_SOURCE_DIR}/lumex
            --compiler ${CMAKE_CXX_COMPILER} --std 11 --jobs 4
            "--cxx-flags=${CMAKE_CXX_FLAGS} $<FILTER:$<TARGET_PROPERTY:lumex_gtest_1_12,COMPILE_OPTIONS>,INCLUDE,^-stdlib=>"
    )
    set_tests_properties(lint.headers_standalone PROPERTIES
        LABELS "lint"
        PROCESSORS 4
        TIMEOUT 900
        SKIP_RETURN_CODE 77)
else()
    message(STATUS "Skipping lint.headers_standalone: no Python 3 interpreter")
endif()

# Two vendored GoogleTest trees (not FetchContent):
#   1.12.1 for C++11/14 tests, 1.18.0 for C++17+ tests.
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/LumexGoogleTest.cmake")
include(GoogleTest)

# The C++ standards of every test module (one suite per module and standard),
# read by lumex_add_standard_suites.
include("${CMAKE_CURRENT_LIST_DIR}/LumexTestStandards.cmake")

# Header-only helpers of the concurrency tests (no library dependency).
add_subdirectory(support)

lumex_add_subdirectory_if(LUMEX_BUILD_APPLIED applied)
lumex_add_subdirectory_if(LUMEX_BUILD_CORE core)
lumex_add_subdirectory_if(LUMEX_BUILD_XML xml)
lumex_add_subdirectory_if(LUMEX_BUILD_FUZZERS fuzz)

# Run a selected test from a copy of its executable under a long Unicode
# path. Derive its CTest prefix from the directory that built the suite.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    function(_lumex_add_module_path_test target case_name)
        if(NOT TARGET ${target})
            return()
        endif()
        get_target_property(_suite_dir ${target} SOURCE_DIR)
        lumex_test_name(_ctest_name long_module_path DIRECTORY "${_suite_dir}")
        add_test(NAME ${_ctest_name}
            COMMAND "${CMAKE_COMMAND}"
                "-DEXE=$<TARGET_FILE:${target}>"
                "-DCASE=${case_name}"
                -P "${CMAKE_CURRENT_LIST_DIR}/support/RunModulePath.cmake")
        if(ARGN)
            set_tests_properties(${_ctest_name} PROPERTIES ${ARGN})
        endif()
    endfunction()

    _lumex_add_module_path_test(LumexUtilityDebugCxx11Tests
        LumexDebugTest.GivenAnUnexportedFunction_WhenItsModuleIsFound_ThenItIsTheExecutableAtItsFileAddress)
    _lumex_add_module_path_test(LumexUtilityDumpCxx11Tests
        LumexCoreDumpExePathTest.GivenRunningExecutable_WhenDefaultDumpDirectory_ThenSucceedsWithDumps)
    if(NOT LUMEX_LOGGER_CONFIG_FORMAT_NORMALIZED STREQUAL "YAML")
        _lumex_add_module_path_test(LumexLoggerLoggerCxx11Tests
            LumexLoggerRereadTest.GivenTheSingleton_WhenAskedForTheTriggerFileDirectory_ThenAFileThereEnablesIt
            RESOURCE_LOCK lumex_logger_trigger_file)
    endif()
endif()

# The C++ data of the units tests (lumex/tests/core/units/oracle) is what the
# oracle script writes: a catalog test compares every row with it, so a file
# that was edited by hand, or an oracle that changed without regenerating it,
# must fail here. Needs Python 3.8 or later (the script uses the standard
# library only); without an interpreter the test is not registered.
if(Python3_Interpreter_FOUND AND LUMEX_BUILD_CORE AND LUMEX_BUILD_UNITS)
    set(_ctest_name units.oracle_up_to_date)
    add_test(NAME ${_ctest_name}
        COMMAND ${Python3_EXECUTABLE} -I
            ${LumexLib_SOURCE_DIR}/lumex/tests/core/units/oracle/oracle_units.py
            --check
            ${LumexLib_SOURCE_DIR}/lumex/tests/core/units/oracle/LumexUnitsOracleData.hpp
    )
    set_tests_properties(${_ctest_name} PROPERTIES LABELS "lint")
endif()

# The headers and the umbrella of core/units are ASCII: the symbols are UTF-8
# escapes and the comments name a character as U+XXXX, so that a unit compiles
# the same with and without /utf-8 (cl.exe reports C4819, an error under /WX,
# for a byte that the code page of the source cannot represent).
if(Python3_Interpreter_FOUND AND LUMEX_BUILD_CORE AND LUMEX_BUILD_UNITS)
    add_test(NAME lint.units_ascii
        COMMAND ${Python3_EXECUTABLE} -I
            ${LumexLib_SOURCE_DIR}/Scripts/CodeTools/check_ascii_files.py
            --check
            ${LumexLib_SOURCE_DIR}/lumex/core/units/LumexUnits
            ${LumexLib_SOURCE_DIR}/lumex/core/units/api
            ${LumexLib_SOURCE_DIR}/lumex/core/units/data
    )
    set_tests_properties(lint.units_ascii PROPERTIES LABELS "lint")
endif()

# The dispatch of the UTF-8 validation (core/unicode) on CPUs that this machine
# does not have: the C++11 suite of lumex/tests/core/unicode/utf under
# qemu-x86_64 or qemu-i386 (qemu-user) with the model of an older CPU, and the variant that
# the CPU must get named by LUMEX_TEST_EXPECT_UTF8_VARIANT (the dispatch tests
# of LumexUtf8ValidateSimd.cxx11.tests.cpp read it). Core 2 has SSSE3 only;
# Haswell without AVX2 has AVX, and without XSAVE has no OS support for YMM
# registers; qemu64 has no SSSE3. The routines run on the emulated CPU too,
# so an instruction that the model lacks would stop the test. x86 Linux hosts
# with qemu-x86_64 (a 64-bit build) or qemu-i386 (a 32-bit one), and not in a
# sanitizer tree (the sanitizer runtimes map shadow memory that qemu-user does
# not give them).
set(_lumex_qemu_x86 "")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux"
   AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|i[3-6]86|x86)$"
   AND NOT CMAKE_CROSSCOMPILING)
    # qemu-x86_64 runs a 64-bit binary only and qemu-i386 a 32-bit one (-m32)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        find_program(LUMEX_QEMU_X86_64 qemu-x86_64)
        set(_lumex_qemu_x86 "${LUMEX_QEMU_X86_64}")
    else()
        find_program(LUMEX_QEMU_I386 qemu-i386)
        set(_lumex_qemu_x86 "${LUMEX_QEMU_I386}")
    endif()
endif()
if(_lumex_qemu_x86 AND TARGET LumexUnicodeUtfCxx11Tests
   AND NOT LUMEX_USE_ASAN AND NOT LUMEX_USE_TSAN AND NOT LUMEX_USE_UBSAN)
    set(_lumex_emulated_cpus
        "conroe|Conroe|ssse3"
        "haswell_without_avx2|Haswell,-avx2|ssse3"
        "haswell_without_xsave|Haswell,-xsave|ssse3"
        "qemu64|qemu64|scalar"
        "haswell|Haswell|avx2")
    foreach(_entry IN LISTS _lumex_emulated_cpus)
        string(REPLACE "|" ";" _parts "${_entry}")
        list(GET _parts 0 _label)
        list(GET _parts 1 _model)
        list(GET _parts 2 _variant)
        set(_ctest_name "unicode.utf.emulated_cpu.${_label}")
        add_test(NAME ${_ctest_name}
            COMMAND ${_lumex_qemu_x86} -cpu ${_model}
                $<TARGET_FILE:LumexUnicodeUtfCxx11Tests>
                "--gtest_filter=Utf8ValidateDispatchTest.*:Variants/*")
        set_tests_properties(${_ctest_name} PROPERTIES
            ENVIRONMENT "LUMEX_TEST_EXPECT_UTF8_VARIANT=${_variant}"
            TIMEOUT 900
            LABELS "emulated_cpu")
    endforeach()
endif()
