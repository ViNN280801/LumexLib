# lumex/tests/scripts/CMakeLists.txt
#
# Tests of the scripts the package ships (not of the library): they need a
# Python 3 interpreter and no compiled code.
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/LumexTestNames.cmake")
add_subdirectory(protocol_gen)
