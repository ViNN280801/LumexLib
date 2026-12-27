# lumex/tests/core/exceptions/exception/CMakeLists.txt

# One suite per standard of the module (lumex/tests/LumexTestStandards.cmake):
#   LumexExceptionsExceptionCxx11Tests  the .cxx11.tests.cpp files:
#                                       LumexException,
#                                       LumexExceptionHeader and
#                                       LumexExceptionStringView (the string
#                                       view constructor, an inline wrapper
#                                       over the exported std::string one:
#                                       lumex_string_view in every standard)
#   LumexExceptionsExceptionCxx17Tests  + LumexException.cxx17.tests.cpp:
#                                       std::string_view arguments
#   LumexExceptionsExceptionCxx20Tests  the same files at C++20
# LumexExceptionTestFixtures.hpp holds the fixture the files of every standard
# share.
lumex_add_standard_suites(ExceptionsException
    MODULE exceptions
    LINK ${LUMEX_EXCEPTIONS_TEST_LINK}
    SOURCES LumexExceptionTestFixtures.hpp
    DISCOVER_ARGS
        PROPERTIES RESOURCE_LOCK lumex_exception_crash_dir
    TARGETS_VAR _exceptions_suites
)
lumex_exceptions_test_options(${_exceptions_suites})

# The writer uses the executable's directory even when CTest sets a working
# directory. Give each standard its own crashes/ on Unix. On Windows the
# executable must stay beside its DLLs in bin/.
if(UNIX)
    foreach(_suite IN LISTS _exceptions_suites)
        set_target_properties(${_suite} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/${_suite}.dir")
        foreach(_config IN LISTS CMAKE_CONFIGURATION_TYPES)
            string(TOUPPER "${_config}" _upper)
            set_target_properties(${_suite} PROPERTIES
                RUNTIME_OUTPUT_DIRECTORY_${_upper}
                    "${CMAKE_BINARY_DIR}/bin/${_config}/${_suite}.dir")
        endforeach()
    endforeach()
endif()
