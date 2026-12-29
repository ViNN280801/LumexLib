# Standalone after install:
#   cmake -S . -B build -DLumexLib_DIR=<prefix>/lib/cmake/LumexLib
#   cmake --build build
# The Markdown export needs only lumex::protocol. The JSON export of the
# second example also needs nlohmann/json 3.x from the consumer: standalone
# builds find it with find_package(nlohmann_json) and skip that example, with a
# message, when they do not. The example prints the JSON document only when the
# library was built with the option LUMEX_PROTOCOL_WITH_JSON (the macro of the
# same name reaches the example through lumex::protocol), and needs the header
# only then.
#
# The examples of the dialogue (client, simulator, reconnect, and the two of a
# table described in JSON and in XML) also need lumex::transport, with its
# protocol, framing and testing parts, and are built when that target exists:
# standalone, when the installed package has it. The last two also need a
# Python 3.8 interpreter for lumex_protocol_generate.
#
# In-tree: gated by lumex/examples/CMakeLists.txt via LUMEX_BUILD_* options;
# the vendored 3rdparty/library/nlohmann copy is used.

cmake_minimum_required(VERSION 3.16)
# A project of its own: standalone after install, a subproject in the tree.
project(LumexExamplesProtocol LANGUAGES CXX)
include(${CMAKE_CURRENT_LIST_DIR}/../cmake/LumexExampleHelpers.cmake)
lumex_example_executable(
  NAME LumexProtocolExampleIndex
  SOURCE example_protocol_index.cpp
  LINK lumex::protocol
  REQUIRE_TARGET lumex::protocol
  CXX_STANDARD 11
)

# The export example prints the JSON document only when the library was built
# with LUMEX_PROTOCOL_WITH_JSON, and then it needs nlohmann/json 3.x. In the
# tree the vendored copy is used. Standalone, the definition of the installed
# lumex::protocol says whether the library wants it; without it the example is
# skipped with a message, and the directory still configures and builds.
set(_lumex_protocol_json_target "")
set(_lumex_protocol_export_ready TRUE)
if(COMMAND lumex_setup_nlohmann_json)
  if(LUMEX_PROTOCOL_WITH_JSON)
    lumex_setup_nlohmann_json()
    set(_lumex_protocol_json_target nlohmann_json::nlohmann_json)
  endif()
else()
  get_target_property(_lumex_protocol_definitions lumex::protocol
    INTERFACE_COMPILE_DEFINITIONS)
  if(_lumex_protocol_definitions MATCHES "LUMEX_PROTOCOL_WITH_JSON")
    find_package(nlohmann_json 3 QUIET)
    if(TARGET nlohmann_json::nlohmann_json)
      set(_lumex_protocol_json_target nlohmann_json::nlohmann_json)
    else()
      set(_lumex_protocol_export_ready FALSE)
      message(STATUS
        "LumexProtocolExampleExport skipped: lumex::protocol was built with "
        "LUMEX_PROTOCOL_WITH_JSON and nlohmann/json 3.x was not found "
        "(find_package (nlohmann_json 3))")
    endif()
  endif()
endif()
if(_lumex_protocol_export_ready)
  lumex_example_executable(
    NAME LumexProtocolExampleExport
    SOURCE example_protocol_export.cpp
    LINK lumex::protocol
    REQUIRE_TARGET lumex::protocol
    CXX_STANDARD 11
  )
  if(_lumex_protocol_json_target)
    target_link_libraries(LumexProtocolExampleExport
      PRIVATE ${_lumex_protocol_json_target})
  endif()
endif()

# Both examples finish at once; a hung one is a failure, not a wait.
if(NOT CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR AND LUMEX_BUILD_TESTS)
  foreach(_example LumexProtocolExampleIndex LumexProtocolExampleExport)
    lumex_example_test_name(_ctest_name ${_example})
    set_tests_properties(${_ctest_name} PROPERTIES TIMEOUT 60)
  endforeach()
endif()

# The tutorials: the fields and the layouts, and the parameter registries, on
# invented devices. They talk to nothing.
lumex_example_executable(
  NAME LumexProtocolExampleFields
  SOURCE example_protocol_fields.cpp
  LINK lumex::protocol
  REQUIRE_TARGET lumex::protocol
  CXX_STANDARD 11
  TEST_TIMEOUT 60
)
lumex_example_executable(
  NAME LumexProtocolExampleRegistry
  SOURCE example_protocol_registry.cpp
  LINK lumex::protocol
  REQUIRE_TARGET lumex::protocol
  CXX_STANDARD 11
  TEST_TIMEOUT 60
)

# The dialogue examples talk to a simulated device through lumex::transport
# (its protocol, framing and testing parts: LUMEX_TRANSPORT_WITH_PROTOCOL and
# LUMEX_TRANSPORT_WITH_TESTING reach the examples through the target). They
# run anywhere: the device is a simulator in the program, reached over a
# socket of the loopback interface or over mock transports, and they say so
# when the library was built without those parts.
if(TARGET lumex::transport)
  lumex_example_executable(
    NAME LumexProtocolExampleClient
    SOURCE example_protocol_client.cpp
    LINK lumex::protocol lumex::transport Threads::Threads
    REQUIRE_TARGET lumex::transport
    CXX_STANDARD 11
    TEST_TIMEOUT 60
  )
  # A session that reconnects under a client, and a search for devices.
  lumex_example_executable(
    NAME LumexProtocolExampleReconnect
    SOURCE example_protocol_reconnect.cpp
    LINK lumex::protocol lumex::transport Threads::Threads
    REQUIRE_TARGET lumex::transport
    CXX_STANDARD 11
    TEST_TIMEOUT 60
  )
  lumex_example_executable(
    NAME LumexProtocolExampleSimulator
    SOURCE example_protocol_simulator.cpp
    LINK lumex::protocol lumex::transport
    REQUIRE_TARGET lumex::transport
    CXX_STANDARD 11
    TEST_TIMEOUT 60
  )

  # The same stage lamp described in a file instead of written in C++, one
  # example per format: lumex_protocol_generate (a function of the package,
  # also standalone after find_package) runs Python 3.8 or later at build time
  # and writes lamp.protocol.json.hpp and lamp.protocol.xml.hpp into the build
  # directory; a mistake in a description is a line of the build output with
  # the file, the line and the column. The package carries the descriptions
  # (share/examples/protocol) and the generator (share/lumex/tools). Without a
  # Python 3.8 interpreter (pass -DPython3_EXECUTABLE=<python>) the two are
  # skipped, with a message.
  find_package(Python3 3.8 COMPONENTS Interpreter QUIET)
  if(Python3_Interpreter_FOUND)
    lumex_example_executable(
      NAME LumexProtocolExampleJson
      SOURCE example_protocol_json.cpp
      LINK lumex::protocol lumex::transport Threads::Threads
      REQUIRE_TARGET lumex::transport
      CXX_STANDARD 11
      TEST_TIMEOUT 60
    )
    lumex_protocol_generate(TARGET LumexProtocolExampleJson
      DESCRIPTION ${CMAKE_CURRENT_LIST_DIR}/lamp.protocol.json)
    lumex_example_executable(
      NAME LumexProtocolExampleXml
      SOURCE example_protocol_xml.cpp
      LINK lumex::protocol lumex::transport Threads::Threads
      REQUIRE_TARGET lumex::transport
      CXX_STANDARD 11
      TEST_TIMEOUT 60
    )
    lumex_protocol_generate(TARGET LumexProtocolExampleXml
      DESCRIPTION ${CMAKE_CURRENT_LIST_DIR}/lamp.protocol.xml)
  else()
    message(STATUS
      "LumexProtocolExampleJson and LumexProtocolExampleXml skipped: no Python "
      "3.8 interpreter for lumex_protocol_generate")
  endif()
endif()
