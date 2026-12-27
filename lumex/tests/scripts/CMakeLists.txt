# lumex/tests/scripts/CMakeLists.txt
#
# Tests of the scripts the package ships (not of the library): they need a
# Python 3 interpreter and no compiled code.
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/LumexTestNames.cmake")
add_subdirectory(protocol_gen)

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    lumex_test_name(_ctest_name doxygen)
    add_test(NAME ${_ctest_name}
        COMMAND ${Python3_EXECUTABLE} -B -m unittest -v test_doxygen
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    set_tests_properties(${_ctest_name} PROPERTIES LABELS "scripts" TIMEOUT 30)
endif()
