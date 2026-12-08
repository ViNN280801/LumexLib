# lumex/tests/scripts/protocol_gen/CMakeLists.txt
#
# scripts.protocol_gen.<module>: the tests of Scripts/ProtocolTools/
# lumex_protocol_gen.py, which writes the C++ table of a protocol from a JSON
# or an XML description. Python unittest, standard library only (the schema
# tests use jsonschema and lxml when the interpreter has them and are skipped
# otherwise). The script itself runs on Python 3.8 and later.
#
#   readers    the JSON and XML readers, positions, syntax errors
#   checks     every rule of a description, with its line, column and message
#   emit       the forms of the table, the golden headers of the examples
#   cli        exit codes, what is written, --check, the time stamp
#   schemas    the JSON Schema, the XSD, the lists copied from the C++ side
#
# LUMEX_UPDATE_GOLDEN=1 in the environment rewrites the golden headers.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(NOT Python3_Interpreter_FOUND)
    message(STATUS "Skipping scripts.protocol_gen: no Python 3 interpreter")
    return()
endif()
foreach(_module readers checks emit cli schemas)
    lumex_test_name(_ctest_name ${_module})
    add_test(NAME ${_ctest_name}
        COMMAND ${Python3_EXECUTABLE} -B -m unittest -v test_${_module}
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    set_tests_properties(${_ctest_name} PROPERTIES
        LABELS "scripts;protocol_gen" TIMEOUT 120)
endforeach()
