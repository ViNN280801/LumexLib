# cmake/LumexProtocolGenerate.cmake
#
# lumex_protocol_generate: the C++ table of a protocol from a JSON or XML
# description (Scripts/ProtocolTools/lumex_protocol_gen.py, schema version 1).
#
#   lumex_protocol_generate(
#     TARGET <target>            # the target that includes the header
#     DESCRIPTION <file>         # .json or .xml, relative to the source dir
#     [OUTPUT <header>]          # default: <binary dir>/lumex_generated/<target>/<description file name>.hpp
#     [CHECK_IN <header>]        # the header is kept in the source tree
#     [SCOPE PRIVATE|PUBLIC|INTERFACE]   # of the include directory
#     [PYTHON <executable>]      # default: Python3_EXECUTABLE, else find_package (Python3 3.8)
#     [GENERATOR_TARGET <var>]   # out: the name of the custom target that makes (or checks) the header
#     [UPDATE_TARGET <var>]      # out: with CHECK_IN, the name of the target that writes it, else empty
#   )
#
# At build time a custom command runs the script when the description (or the
# script) changes; the header keeps its time stamp when its text does not
# change, so nothing recompiles for nothing. The target depends on the
# generated header (add_dependencies) and gets its directory in its include
# path. An error of the description is a line "file:line:col: error: ..." in
# the build output and fails the build.
#
# CHECK_IN <header>: the header lives in the source tree (for a team that
# reviews generated code, or builds without Python). The build then only
# checks that the committed header is what the description gives and fails
# when it is not; the update target (not part of ALL) writes it. Its name is
# lumex_protocol_<id>_update, where <id> is "<target>_<description file name>"
# written as a C identifier (every other character becomes '_'): the
# GENERATOR_TARGET and UPDATE_TARGET arguments give the names without the
# rule. Without Python the check is skipped, with a warning.
#
# A target takes one description of a file name: two descriptions of the same
# file name (in different directories) for one target would make the same
# custom target, and are refused here with a message of this function.
#
# Where the script is: LUMEX_PROTOCOL_TOOLS_DIR, set before this file is
# included by LumexLib's own CMakeLists.txt (the checkout) and by
# LumexLibConfig.cmake (share/lumex/tools of the package); LUMEX_PROTOCOL_INCLUDE_DIR
# is the include directory that holds lumex/ (for the list of platform macro
# names the script refuses).

include_guard(GLOBAL)

if(NOT LUMEX_PROTOCOL_TOOLS_DIR)
    set(LUMEX_PROTOCOL_TOOLS_DIR "${CMAKE_CURRENT_LIST_DIR}/../Scripts/ProtocolTools")
endif()
if(NOT LUMEX_PROTOCOL_INCLUDE_DIR)
    set(LUMEX_PROTOCOL_INCLUDE_DIR "${CMAKE_CURRENT_LIST_DIR}/..")
endif()
get_filename_component(_lumex_protocol_tools "${LUMEX_PROTOCOL_TOOLS_DIR}" ABSOLUTE)
get_filename_component(_lumex_protocol_include "${LUMEX_PROTOCOL_INCLUDE_DIR}" ABSOLUTE)
set_property(GLOBAL PROPERTY LUMEX_PROTOCOL_GEN_TOOLS_DIR "${_lumex_protocol_tools}")
set_property(GLOBAL PROPERTY LUMEX_PROTOCOL_GEN_INCLUDE_DIR "${_lumex_protocol_include}")
unset(_lumex_protocol_tools)
unset(_lumex_protocol_include)

function(lumex_protocol_generate)
    cmake_parse_arguments(ARG "" "TARGET;DESCRIPTION;OUTPUT;CHECK_IN;SCOPE;PYTHON;GENERATOR_TARGET;UPDATE_TARGET" "" ${ARGN})
    if(ARG_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR
            "lumex_protocol_generate: unexpected arguments: ${ARG_UNPARSED_ARGUMENTS}")
    endif()
    if(NOT ARG_TARGET OR NOT ARG_DESCRIPTION)
        message(FATAL_ERROR "lumex_protocol_generate: TARGET and DESCRIPTION are required")
    endif()
    if(NOT TARGET ${ARG_TARGET})
        message(FATAL_ERROR
            "lumex_protocol_generate: ${ARG_TARGET} is not a target (create it first)")
    endif()
    if(ARG_OUTPUT AND ARG_CHECK_IN)
        message(FATAL_ERROR
            "lumex_protocol_generate: OUTPUT and CHECK_IN exclude each other")
    endif()

    get_property(_tools GLOBAL PROPERTY LUMEX_PROTOCOL_GEN_TOOLS_DIR)
    get_property(_include GLOBAL PROPERTY LUMEX_PROTOCOL_GEN_INCLUDE_DIR)
    set(_script "${_tools}/lumex_protocol_gen.py")
    if(NOT EXISTS "${_script}")
        message(FATAL_ERROR
            "lumex_protocol_generate: the generator is not at ${_script}")
    endif()

    get_filename_component(_description "${ARG_DESCRIPTION}" ABSOLUTE
        BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    if(NOT EXISTS "${_description}")
        message(FATAL_ERROR
            "lumex_protocol_generate: the description ${_description} does not exist")
    endif()
    get_filename_component(_file_name "${_description}" NAME)

    if(ARG_CHECK_IN)
        get_filename_component(_header "${ARG_CHECK_IN}" ABSOLUTE
            BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    elseif(ARG_OUTPUT)
        get_filename_component(_header "${ARG_OUTPUT}" ABSOLUTE
            BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
    else()
        set(_header
            "${CMAKE_CURRENT_BINARY_DIR}/lumex_generated/${ARG_TARGET}/${_file_name}.hpp")
    endif()
    get_filename_component(_directory "${_header}" DIRECTORY)
    get_filename_component(_header_name "${_header}" NAME)

    # The interpreter: the caller's, the one of find_package, or the one found now.
    if(ARG_PYTHON)
        # A path, or a name that the search path knows; a name that leads
        # nowhere is no interpreter (the message below, not a failed build).
        set(_python "")
        if(EXISTS "${ARG_PYTHON}")
            set(_python "${ARG_PYTHON}")
        else()
            unset(_lumex_protocol_python CACHE)
            find_program(_lumex_protocol_python NAMES "${ARG_PYTHON}")
            if(_lumex_protocol_python)
                set(_python "${_lumex_protocol_python}")
            endif()
            unset(_lumex_protocol_python CACHE)
        endif()
    else()
        if(NOT Python3_EXECUTABLE)
            find_package(Python3 3.8 COMPONENTS Interpreter QUIET)
        endif()
        set(_python "${Python3_EXECUTABLE}")
    endif()
    if(NOT _python)
        set(_given "")
        if(ARG_PYTHON)
            set(_given " (PYTHON '${ARG_PYTHON}' is not an interpreter that exists)")
        endif()
        if(ARG_CHECK_IN)
            message(WARNING
                "lumex_protocol_generate: no Python 3.8 interpreter, the header "
                "${_header} is not checked against ${_file_name}")
        else()
            message(FATAL_ERROR
                "lumex_protocol_generate: a Python 3.8 interpreter is needed to "
                "generate ${_header_name} from ${_file_name} (set Python3_EXECUTABLE, "
                "pass PYTHON, or keep the header in the source tree with CHECK_IN)${_given}")
        endif()
    endif()

    string(MAKE_C_IDENTIFIER "${ARG_TARGET}_${_file_name}" _id)
    set(_generator_target "lumex_protocol_${_id}")
    if(TARGET ${_generator_target})
        message(FATAL_ERROR
            "lumex_protocol_generate: ${ARG_TARGET} already has a description "
            "named ${_file_name} (the target ${_generator_target} exists): give "
            "the descriptions of one target different file names")
    endif()
    set(_command "${_python}" "${_script}" "${_description}" -o "${_header}"
        --lumex-include "${_include}")

    if(ARG_CHECK_IN)
        if(_python)
            add_custom_target(${_generator_target}
                COMMAND ${_command} --check
                COMMENT "Checking ${_header_name} against ${_file_name}"
                VERBATIM)
            add_custom_target(${_generator_target}_update
                COMMAND ${_command}
                COMMENT "Writing ${_header} from ${_file_name}"
                VERBATIM)
            add_dependencies(${ARG_TARGET} ${_generator_target})
        endif()
    else()
        add_custom_command(
            OUTPUT "${_header}"
            COMMAND ${_command}
            DEPENDS "${_description}" "${_script}"
            COMMENT "Generating ${_header_name} from ${_file_name}"
            VERBATIM)
        add_custom_target(${_generator_target} DEPENDS "${_header}")
        add_dependencies(${ARG_TARGET} ${_generator_target})
    endif()

    if(ARG_SCOPE)
        set(_scope "${ARG_SCOPE}")
    else()
        get_target_property(_type ${ARG_TARGET} TYPE)
        if(_type STREQUAL "INTERFACE_LIBRARY")
            set(_scope INTERFACE)
        else()
            set(_scope PRIVATE)
        endif()
    endif()
    target_include_directories(${ARG_TARGET} ${_scope} "${_directory}")

    if(ARG_GENERATOR_TARGET)
        set(${ARG_GENERATOR_TARGET} "" PARENT_SCOPE)
        if(TARGET ${_generator_target})
            set(${ARG_GENERATOR_TARGET} "${_generator_target}" PARENT_SCOPE)
        endif()
    endif()
    if(ARG_UPDATE_TARGET)
        set(${ARG_UPDATE_TARGET} "" PARENT_SCOPE)
        if(TARGET ${_generator_target}_update)
            set(${ARG_UPDATE_TARGET} "${_generator_target}_update" PARENT_SCOPE)
        endif()
    endif()
endfunction()
