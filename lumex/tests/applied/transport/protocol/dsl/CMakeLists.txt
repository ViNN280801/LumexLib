# lumex/tests/applied/transport/protocol/dsl/CMakeLists.txt

# LumexTransportProtocolDslCxx<std>Tests: the dialogue vocabulary over the
# synthetic pump table (LumexDialogueTestTables.hpp): the reply kinds as the
# index describes and exports them, the row options in the run-time entries,
# the traits of a row and of a protocol, the protocol options of a header.
# The vocabulary is header-only over core/protocol and does not change
# between C++11 and C++20 but for the GoogleTest version: C++11 and C++20.
#
# LumexDescribedTables and LumexDescribedKiln test the tables that
# lumex_protocol_generate writes from JSON and XML descriptions (the words of
# the dialogue are the ones the generated header uses): the stage lamp of
# lumex/examples/protocol, which they compare with the hand-written lamp (the
# Markdown export of both layers, the wires, the identity reader), and the kiln
# of lumex/tests/scripts/protocol_gen/data, which has what the lamp does not.
# They need the wires (framing) and the transport headers, so a build without
# the framing module leaves them out.
lumex_effective_on(_dsl_with_framing LUMEX_BUILD_FRAMING)
set(_dsl_link lumex::protocol)
set(_dsl_exclude "")
if(_dsl_with_framing)
    list(APPEND _dsl_link lumex::transport lumex::framing)
else()
    set(_dsl_exclude
        LumexDescribedTables.cxx11.tests.cpp
        LumexDescribedKiln.cxx11.tests.cpp)
endif()
lumex_add_standard_suites(TransportProtocolDsl
    MODULE transport
    STANDARDS 11 20
    LINK ${_dsl_link}
    EXCLUDE ${_dsl_exclude}
    SOURCES LumexDialogueTestTables.hpp
    TARGETS_VAR _lumex_dsl_targets
)
if(_dsl_with_framing)
    foreach(_target IN LISTS _lumex_dsl_targets)
        lumex_protocol_generate(TARGET ${_target}
            DESCRIPTION ${LumexLib_SOURCE_DIR}/lumex/examples/protocol/lamp.protocol.json)
        lumex_protocol_generate(TARGET ${_target}
            DESCRIPTION ${LumexLib_SOURCE_DIR}/lumex/examples/protocol/lamp.protocol.xml)
        lumex_protocol_generate(TARGET ${_target}
            DESCRIPTION ${LumexLib_SOURCE_DIR}/lumex/tests/scripts/protocol_gen/data/kiln.protocol.json)
    endforeach()
endif()
