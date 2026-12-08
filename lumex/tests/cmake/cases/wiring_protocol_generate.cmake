# lumex_protocol_generate (protocol tables from a JSON or XML description) is
# wired where a consumer finds it: the root CMakeLists.txt includes the CMake
# file for the checkout and for the projects that embed LumexLib, installs the
# generator, the schemas and the CMake file, and gives the package config the
# places of the script and of the headers; the config includes the file. The
# examples of the descriptions call the function, and the generator's tests
# are registered.

foreach(_file
        cmake/LumexProtocolGenerate.cmake
        Scripts/ProtocolTools/lumex_protocol_gen.py
        Scripts/ProtocolTools/lumex-protocol-1.schema.json
        Scripts/ProtocolTools/lumex-protocol-1.xsd
        lumex/examples/protocol/lamp.protocol.json
        lumex/examples/protocol/lamp.protocol.xml
        lumex/tests/scripts/protocol_gen/CMakeLists.txt)
    if(NOT EXISTS "${LUMEX_SOURCE_DIR}/${_file}")
        message(FATAL_ERROR "${_file} is missing")
    endif()
endforeach()

function(_require_text text pattern what)
    string(FIND "${text}" "${pattern}" _at)
    if(_at EQUAL -1)
        message(FATAL_ERROR "${what}: '${pattern}' not found")
    endif()
endfunction()

file(READ "${LUMEX_SOURCE_DIR}/CMakeLists.txt" _root)
_require_text("${_root}" "include(cmake/LumexProtocolGenerate.cmake)" "CMakeLists.txt")
_require_text("${_root}" "LUMEX_PROTOCOL_TOOLS_DIR" "CMakeLists.txt")
_require_text("${_root}" "Scripts/ProtocolTools/lumex_protocol_gen.py" "the install of the script")
_require_text("${_root}" "lumex-protocol-1.schema.json" "the install of the JSON Schema")
_require_text("${_root}" "lumex-protocol-1.xsd" "the install of the XSD")
_require_text("${_root}" "${CMAKE_INSTALL_DATADIR}/lumex/tools" "the place of the tools")
_require_text("${_root}" "PATH_VARS LUMEX_PROTOCOL_INSTALL_TOOLS_DIR" "the package config")
_require_text("${_root}" "cmake/LumexProtocolGenerate.cmake"  "the install of the CMake file")

file(READ "${LUMEX_SOURCE_DIR}/cmake/LumexLibConfig.cmake.in" _config)
_require_text("${_config}" "@PACKAGE_LUMEX_PROTOCOL_INSTALL_TOOLS_DIR@" "LumexLibConfig.cmake.in")
_require_text("${_config}" "@PACKAGE_LUMEX_PROTOCOL_INSTALL_INCLUDE_DIR@" "LumexLibConfig.cmake.in")
_require_text("${_config}" "LumexProtocolGenerate.cmake" "LumexLibConfig.cmake.in")

file(READ "${LUMEX_SOURCE_DIR}/cmake/LumexProtocolGenerate.cmake" _function)
_require_text("${_function}" "function(lumex_protocol_generate)" "LumexProtocolGenerate.cmake")

# The function is called by the examples of both formats.
file(READ "${LUMEX_SOURCE_DIR}/lumex/examples/protocol/CMakeLists.txt" _examples)
_require_text("${_examples}" "lumex_protocol_generate(TARGET LumexProtocolExampleJson" "examples/protocol")
_require_text("${_examples}" "lumex_protocol_generate(TARGET LumexProtocolExampleXml" "examples/protocol")
_require_text("${_examples}" "lamp.protocol.json" "examples/protocol")
_require_text("${_examples}" "lamp.protocol.xml" "examples/protocol")

# The tests are registered: the scripts directory from the tests root, the
# round trip with the dsl tests of the transport protocol.
file(READ "${LUMEX_SOURCE_DIR}/lumex/tests/CMakeLists.txt" _tests)
_require_text("${_tests}" "add_subdirectory(scripts)" "lumex/tests/CMakeLists.txt")
file(READ "${LUMEX_SOURCE_DIR}/lumex/tests/applied/transport/protocol/dsl/CMakeLists.txt" _dsl_tests)
_require_text("${_dsl_tests}" "lumex_protocol_generate(TARGET" "tests/applied/transport/protocol/dsl")
_require_text("${_dsl_tests}" "kiln.protocol.json" "tests/applied/transport/protocol/dsl")
