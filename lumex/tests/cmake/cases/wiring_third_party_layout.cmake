# Exercise the default source paths without configuring a transport backend.
get_filename_component(_root "${LUMEX_SOURCE_DIR}/3rdparty" ABSOLUTE)
foreach(_helper Asio BoostContext Hidapi NlohmannJson)
    include("${LUMEX_SOURCE_DIR}/cmake/Lumex${_helper}.cmake")
endforeach()

get_property(_asio GLOBAL PROPERTY LUMEX_ASIO_DEFAULT_DIR)
get_property(_boost GLOBAL PROPERTY LUMEX_BOOST_CONTEXT_DEFAULT_DIR)
get_property(_hidapi GLOBAL PROPERTY LUMEX_HIDAPI_DEFAULT_DIR)
if(NOT _asio STREQUAL "${_root}/library/asio/include"
        OR NOT _boost STREQUAL "${_root}/library/boost_context"
        OR NOT _hidapi STREQUAL "${_root}/library/hidapi"
        OR NOT _LUMEX_NLOHMANN_ROOT STREQUAL "${_root}/library")
    message(FATAL_ERROR "Unexpected library paths: ${_asio}, ${_boost}, ${_hidapi}, ${_LUMEX_NLOHMANN_ROOT}")
endif()

file(READ "${LUMEX_SOURCE_DIR}/THIRD-PARTY-NOTICES.md" _notices)
function(_check_source group name file)
    set(_path "3rdparty/${group}/${name}")
    if(NOT EXISTS "${_root}/${group}/${name}/${file}")
        message(FATAL_ERROR "Missing ${_path}/${file}")
    endif()
    if(EXISTS "${_root}/${name}" OR
            (EXISTS "${_root}/library/${name}" AND EXISTS "${_root}/tests/${name}"))
        message(FATAL_ERROR "Duplicate copy of ${name} outside ${_path}")
    endif()
    string(FIND "${_notices}" "${_path}/" _position)
    if(_position EQUAL -1)
        message(FATAL_ERROR "Missing source path ${_path} in THIRD-PARTY-NOTICES.md")
    endif()
endfunction()

_check_source(library asio include/asio.hpp)
_check_source(library boost_context boost/context/fiber.hpp)
_check_source(library hidapi hidapi/hidapi.h)
_check_source(library nlohmann json.hpp)
_check_source(tests googletest-1.12.1 googletest/src/gtest-all.cc)
_check_source(tests googletest-1.18.0 googletest/src/gtest-all.cc)
_check_source(tests relacy relacy/relacy.hpp)

# The test helpers create targets, so script mode can only read their defaults.
file(READ "${LUMEX_SOURCE_DIR}/cmake/LumexGoogleTest.cmake" _gtest)
foreach(_version 1.12.1 1.18.0)
    string(FIND "${_gtest}" "/3rdparty/tests/googletest-${_version}\"" _position)
    if(_position EQUAL -1)
        message(FATAL_ERROR "Missing default source path for GoogleTest ${_version}")
    endif()
endforeach()
file(READ "${LUMEX_SOURCE_DIR}/lumex/tests/core/atomic/smart_ptr/split_count/CMakeLists.txt" _split)
string(FIND "${_split}" "/3rdparty/tests/relacy\"" _position)
if(_position EQUAL -1)
    message(FATAL_ERROR "Missing default source path for Relacy")
endif()
