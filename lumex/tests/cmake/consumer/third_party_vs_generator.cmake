# Run by cmake.consumer_third_party_vs_generator (cl.exe trees only).
#
# The release script builds with a Visual Studio generator, whose ClCompile
# items default to /W1: a third-party target silenced with /w alone then
# makes cl.exe print "warning D9025: overriding '/W1' with '/w'", a warning
# line in the release log. Configures the third_party_boost_context fixture
# with VS_GENERATOR and a Boost DLL linkage macro. The vendored Boost.Context is
# static, so both its sources and its consumer must build without DLL imports.
#
# Required: LUMEX_SOURCE_DIR, WORK_DIR, VS_GENERATOR, DYN_LINK_MACRO.

foreach(_var LUMEX_SOURCE_DIR WORK_DIR VS_GENERATOR DYN_LINK_MACRO)
    if(NOT DEFINED ${_var} OR "${${_var}}" STREQUAL "")
        message(FATAL_ERROR "third_party_vs_generator: ${_var} is required")
    endif()
endforeach()

file(REMOVE_RECURSE "${WORK_DIR}")
execute_process(
    COMMAND "${CMAKE_COMMAND}"
        -S "${LUMEX_SOURCE_DIR}/lumex/tests/cmake/consumer/third_party_boost_context"
        -B "${WORK_DIR}" -G "${VS_GENERATOR}" -A x64
        "-DLUMEX_SOURCE_DIR=${LUMEX_SOURCE_DIR}"
        "-DCMAKE_CXX_FLAGS_INIT=/D${DYN_LINK_MACRO}"
    RESULT_VARIABLE _rc
    OUTPUT_VARIABLE _out
    ERROR_VARIABLE _out
)
if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "third_party_vs_generator: configure failed (${_rc})\n${_out}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" --build "${WORK_DIR}" --config Release
            --target third_party_boost_context_consumer
    RESULT_VARIABLE _rc
    OUTPUT_VARIABLE _out
    ERROR_VARIABLE _out
)
if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "third_party_vs_generator: build failed (${_rc})\n${_out}")
endif()

string(REGEX MATCHALL "[^\n]*[Ww]arning [A-Z]*[0-9]+[^\n]*" _warnings "${_out}")
if(_warnings)
    string(REPLACE ";" "\n" _warnings "${_warnings}")
    message(FATAL_ERROR
        "third_party_vs_generator: the Boost.Context fixture warns under "
        "${VS_GENERATOR}:\n${_warnings}")
endif()

execute_process(
    COMMAND "${WORK_DIR}/Release/third_party_boost_context_consumer.exe"
    RESULT_VARIABLE _rc
    OUTPUT_VARIABLE _out
    ERROR_VARIABLE _out
)
if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "third_party_vs_generator: consumer failed (${_rc})\n${_out}")
endif()
message(STATUS "third_party_vs_generator: Boost.Context works with ${DYN_LINK_MACRO} under ${VS_GENERATOR}")
