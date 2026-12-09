# lumex/tests/core/math/integer/CMakeLists.txt

# One suite per standard of the module (lumex/tests/LumexTestStandards.cmake):
#   LumexMathIntegerCxx11Tests  the .cxx11 files: the boundary tables of every
#                               function on every type of the set, the SFINAE
#                               checks, both back ends against an exact
#                               reference, and checked_cast / checked_round
#   LumexMathIntegerCxx17Tests  the same files at C++17, plus the
#                               constant-expression checks
#                               (LumexIntegerConstexpr.cxx17.tests.cpp)
#   LumexMathIntegerCxx20Tests  the same files at C++20
# The constexpr level of C++14 is checked ad hoc (the module has no C++14
# suite): the Constexpr file compiled at -std=c++14.
#
# The variants build the C++11 suite once more with the back end of cl.exe
# (CTest suffixes .portable.cxx11 and .portable_no_int128.cxx11):
#   portable            LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW=0, so the
#                       public functions use detail::portable; the test
#                       reference stays the overflow builtins; GNU mode
#   portable_no_int128  the same without __int128 on Linux
#                       (-U__SIZEOF_INT128__, so LUMEX_HAS_INT128 is 0 as on
#                       cl.exe) and with the exact reference of
#                       LumexIntegerTestTypes.hpp in place of the builtins
#                       (LUMEX_TEST_INTEGER_BUILTIN_ORACLE=0)
# LUMEX_TEST_INTEGER_EXPECT_BUILTIN_BACKEND=0 tells the dispatch test which
# back end the build must have chosen.
lumex_add_standard_suites(MathInteger
    MODULE math.integer
    LINK
        lumex::math
    SOURCES
        LumexIntegerTestTypes.hpp
    TARGETS_VAR _lumex_math_integer_targets
    VARIANT portable
        DEFINITIONS
            LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW=0
            LUMEX_TEST_INTEGER_EXPECT_BUILTIN_BACKEND=0
    VARIANT portable_no_int128
        DEFINITIONS
            LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW=0
            LUMEX_TEST_INTEGER_EXPECT_BUILTIN_BACKEND=0
            LUMEX_TEST_INTEGER_BUILTIN_ORACLE=0
)
# On GCC and Clang the variant portable is built in the GNU mode
# (-std=gnu++11), where std::is_floating_point takes __float128 and
# std::is_integral __int128: the SFINAE checks of the casts then see a
# floating-point type wider than long double, and the type set must stay the
# same as in the strict mode. The flag is a compile option, the last -std
# wins: CXX_EXTENSIONS is reset to OFF for every target that has a standard
# (MaximumStandardCompliance of CMakeRoutines). __SIZEOF_INT128__ is undefined
# on Linux only: the MinGW-w64 headers no longer compile without it, and cl.exe
# has no __int128 anyway.
if(NOT MSVC)
    foreach(_target IN LISTS _lumex_math_integer_targets)
        if(_target MATCHES "PortableCxx11")
            target_compile_options(${_target} PRIVATE -std=gnu++11)
        elseif(_target MATCHES "NoInt128"
               AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
            target_compile_options(${_target} PRIVATE -U__SIZEOF_INT128__)
        endif()
    endforeach()
endif()
