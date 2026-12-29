# cmake/LumexNlohmannJson.cmake
#
# Vendored nlohmann/json 3.12.0 single-header under 3rdparty/library/nlohmann/.
# Called when LUMEX_WITH_FIELD_REFLECTION is ON, when logger JSON config
# is compiled, and when settings finds the header (LumexSettingsJSON).
# Creates an in-tree INTERFACE target that is NOT exported (exporting it
# would require a find_dependency in the package config). Use PRIVATE and
# BUILD_INTERFACE together: static archives pass even PRIVATE dependencies
# on to the linker. Do not attach the header to a consumer-facing
# INTERFACE target: the include directory would override the consumer's
# own <nlohmann/json.hpp>.

# Resolve against this file, not CMAKE_SOURCE_DIR: when a parent project
# embeds LumexLib, CMAKE_SOURCE_DIR is the parent's root. Captured at include
# time because CMAKE_CURRENT_LIST_DIR inside a function is the caller's dir.
get_filename_component(_LUMEX_NLOHMANN_ROOT
    "${CMAKE_CURRENT_LIST_DIR}/../3rdparty/library" ABSOLUTE)

function(lumex_setup_nlohmann_json)
    set(_nlohmann_root "${_LUMEX_NLOHMANN_ROOT}")
    set(_nlohmann_hdr "${_nlohmann_root}/nlohmann/json.hpp")
    if(NOT EXISTS "${_nlohmann_hdr}")
        message(FATAL_ERROR
            "LUMEX_WITH_FIELD_REFLECTION=ON requires ${_nlohmann_hdr} "
            "(nlohmann/json 3.12.0 single-include).")
    endif()

    if(NOT TARGET nlohmann_json)
        add_library(nlohmann_json INTERFACE)
        set_property(TARGET nlohmann_json PROPERTY
            INTERFACE_LUMEX_JSON_HEADER "${_nlohmann_hdr}")
        add_library(nlohmann_json::nlohmann_json ALIAS nlohmann_json)
        target_include_directories(nlohmann_json INTERFACE
            $<BUILD_INTERFACE:${_nlohmann_root}>
        )
    endif()
endfunction()
