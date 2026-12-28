# Before C++17, binding a reference to a CRC spec constant requires an
# out-of-line definition. LumexCrcSpecStorage.cpp supplies one for each spec
# named in LUMEX_CRC_SPEC_LIST. An omission can go unnoticed from C++17.

file(READ "${LUMEX_SOURCE_DIR}/lumex/core/crc/parametric/LumexCrcParametric.hpp"
    _header)
file(READ "${LUMEX_SOURCE_DIR}/lumex/core/crc/parametric/LumexCrcSpecStorage.cpp"
    _storage)

# A spec definition starts a line and opens its body on the next one.
string(REGEX MATCHALL "\nstruct crc[A-Za-z0-9_]+_spec_t\n{" _definitions
    "${_header}")
list(LENGTH _definitions _count)
if(_count LESS 100)
    message(FATAL_ERROR
        "expected over 100 CRC specs in LumexCrcParametric.hpp, found "
        "${_count}: the pattern no longer matches the header")
endif()

string(FIND "${_storage}" "#define LUMEX_CRC_SPEC_LIST(X)" _list_pos)
if(_list_pos EQUAL -1)
    message(FATAL_ERROR
        "LumexCrcSpecStorage.cpp does not define LUMEX_CRC_SPEC_LIST")
endif()

set(_missing "")
foreach(_definition IN LISTS _definitions)
    string(REGEX REPLACE "\nstruct (crc[A-Za-z0-9_]+_spec_t)\n{" "\\1" _name
        "${_definition}")
    string(FIND "${_storage}" "X (${_name})" _pos)
    if(_pos EQUAL -1)
        list(APPEND _missing "${_name}")
    endif()
endforeach()

if(_missing)
    string(REPLACE ";" "\n  " _list "${_missing}")
    message(FATAL_ERROR
        "CRC specs missing from LUMEX_CRC_SPEC_LIST in LumexCrcSpecStorage.cpp:"
        "\n  ${_list}")
endif()
