# The consumer fixtures that switch modules off by a list
#
#   foreach(_opt BASE64 CRC ... )
#       set(LUMEX_BUILD_${_opt} OFF CACHE BOOL "" FORCE)
#   endforeach()
#
# A module that such a list does not name, and the fixture does not set ON,
# stays ON by its default (cmake/LumexOptions.cmake). When it requires a
# module that the list switched off, the configure of the fixture stops with
# "... is enabled but requires ..." (the units module was missed once,
# af1adc529). The case computes the set of modules that are ON in every such
# fixture (the defaults, minus the OFF lists, plus the explicit `ON`, a group
# switched off as a whole covers its modules) and checks every edge of
# lumex_check_module_dependencies against it: each module that is ON has the
# modules it requires ON. Most fixtures leave the independent header-only
# modules (atomic, contracts, hazard_pointer, smart_ptr, unicode) ON on
# purpose, so the requirement is the edges and not "every default-ON module
# is in the list".
#
# The second half plants the defect: a copy of one fixture without one module
# in its list must be reported.

include("${LUMEX_SOURCE_DIR}/cmake/LumexModules.cmake")

# The modules that are ON by default: the option lines of LumexOptions.cmake
# that end in ON, for the names of the module lists.
function(_default_on_modules out)
    file(READ "${LUMEX_SOURCE_DIR}/cmake/LumexOptions.cmake" _options)
    # The descriptions hold semicolons, which would split a match.
    string(REPLACE ";" "," _options "${_options}")
    string(REGEX MATCHALL "option\\(LUMEX_BUILD_[A-Z0-9_]+ \"[^\"]*\" ON\\)"
        _lines "${_options}")
    set(_on "")
    foreach(_line IN LISTS _lines)
        string(REGEX REPLACE "^option\\(LUMEX_BUILD_([A-Z0-9_]+) .*$" "\\1"
            _name "${_line}")
        if("LUMEX_BUILD_${_name}" IN_LIST LUMEX_CORE_MODULE_OPTIONS
            OR "LUMEX_BUILD_${_name}" IN_LIST LUMEX_APPLIED_MODULE_OPTIONS
            OR _name STREQUAL "XML")
            list(APPEND _on "${_name}")
        endif()
    endforeach()
    set(${out} "${_on}" PARENT_SCOPE)
endfunction()

# The edges A -> B of lumex_check_module_dependencies, as "A:B" items.
function(_module_edges out)
    file(READ "${LUMEX_SOURCE_DIR}/cmake/LumexModules.cmake" _text)
    string(REGEX MATCHALL
        "lumex_require_module\\(LUMEX_BUILD_[A-Z0-9_]+ LUMEX_BUILD_[A-Z0-9_]+\\)"
        _calls "${_text}")
    set(_edges "")
    foreach(_call IN LISTS _calls)
        string(REGEX REPLACE
            "^lumex_require_module\\(LUMEX_BUILD_([A-Z0-9_]+) LUMEX_BUILD_([A-Z0-9_]+)\\)$"
            "\\1:\\2" _edge "${_call}")
        list(APPEND _edges "${_edge}")
    endforeach()
    set(${out} "${_edges}" PARENT_SCOPE)
endfunction()

# Reports into <errors_var> the edges "A requires B" that the fixture file
# breaks: A is ON (by default or set ON) and B is switched off by a list.
# <listed_var> receives the number of the modules found in its OFF lists (a
# fixture without such a list is not one of these and reports nothing).
function(_check_fixture path modules edges errors_var listed_var)
    file(READ "${path}" _text)
    set(_off "")
    set(_on "")
    string(REGEX MATCHALL
        "foreach\\(_opt[ \t\r\n]+[^)]*\\)[ \t\r\n]+set\\(LUMEX_BUILD_\\$\\{_opt\\} (OFF|ON)"
        _loops "${_text}")
    foreach(_loop IN LISTS _loops)
        string(REGEX REPLACE "^foreach\\(_opt[ \t\r\n]+([^)]*)\\).*$" "\\1"
            _names "${_loop}")
        string(REGEX REPLACE "[ \t\r\n]+" ";" _names "${_names}")
        if(_loop MATCHES " ON$")
            list(APPEND _on ${_names})
        else()
            list(APPEND _off ${_names})
        endif()
    endforeach()
    set(_errors "")
    if(_off)
        string(REGEX MATCHALL "set\\(LUMEX_BUILD_[A-Z0-9_]+ (ON|OFF)" _sets "${_text}")
        foreach(_set IN LISTS _sets)
            string(REGEX REPLACE "^set\\(LUMEX_BUILD_([A-Z0-9_]+) (ON|OFF)$"
                "\\1" _name "${_set}")
            if(_set MATCHES " ON$")
                list(APPEND _on "${_name}")
            else()
                list(APPEND _off "${_name}")
            endif()
        endforeach()
        if(_text MATCHES "set\\(LUMEX_BUILD_APPLIED OFF")
            foreach(_option IN LISTS LUMEX_APPLIED_MODULE_OPTIONS)
                string(REPLACE "LUMEX_BUILD_" "" _name "${_option}")
                list(APPEND _off "${_name}")
            endforeach()
        endif()
        if(_text MATCHES "set\\(LUMEX_BUILD_XML OFF")
            list(APPEND _off XML)
        endif()
        set(_is_on "")
        foreach(_module IN LISTS modules)
            if(_module IN_LIST _on OR NOT _module IN_LIST _off)
                list(APPEND _is_on "${_module}")
            endif()
        endforeach()
        foreach(_edge IN LISTS edges)
            string(REPLACE ":" ";" _pair "${_edge}")
            list(GET _pair 0 _from)
            list(GET _pair 1 _to)
            if(_from IN_LIST _is_on AND NOT _to IN_LIST _is_on)
                list(APPEND _errors "${_from} needs ${_to}")
            endif()
        endforeach()
    endif()
    list(LENGTH _off _listed)
    set(${errors_var} "${_errors}" PARENT_SCOPE)
    set(${listed_var} ${_listed} PARENT_SCOPE)
endfunction()

_default_on_modules(_modules)
_module_edges(_edges)
list(LENGTH _edges _edge_count)
if(_edge_count LESS 60)
    message(FATAL_ERROR
        "only ${_edge_count} edges found in cmake/LumexModules.cmake: the "
        "pattern of lumex_require_module changed")
endif()
list(LENGTH _modules _module_count)
if(_module_count LESS 30)
    message(FATAL_ERROR
        "only ${_module_count} default-ON modules found in "
        "cmake/LumexOptions.cmake: the pattern of the option lines changed")
endif()
if(NOT "UNITS" IN_LIST _modules)
    message(FATAL_ERROR "UNITS is not among the default-ON modules")
endif()

set(_dir "${LUMEX_SOURCE_DIR}/lumex/tests/cmake/consumer")
file(GLOB _fixtures "${_dir}/*/CMakeLists.txt")
set(_problems "")
set(_checked 0)
foreach(_fixture IN LISTS _fixtures)
    _check_fixture("${_fixture}" "${_modules}" "${_edges}" _missing _listed)
    if(_listed GREATER 0)
        math(EXPR _checked "${_checked} + 1")
    endif()
    if(_missing)
        string(REPLACE "${_dir}/" "" _short "${_fixture}")
        string(REPLACE ";" ", " _missing "${_missing}")
        list(APPEND _problems "${_short}: ${_missing}")
    endif()
endforeach()
if(_checked LESS 30)
    message(FATAL_ERROR
        "only ${_checked} fixtures with an OFF list found: the pattern of the "
        "lists changed")
endif()
if(_problems)
    string(REPLACE ";" "\n  " _list "${_problems}")
    message(FATAL_ERROR
        "a consumer fixture leaves a module ON whose requirement its OFF list "
        "switched off (the configure would stop):\n  ${_list}")
endif()

# The planted defect: span_no_exceptions without UNITS in its list.
set(_work "${CMAKE_CURRENT_BINARY_DIR}/wiring_consumer_off_lists_plant")
file(REMOVE_RECURSE "${_work}")
file(READ "${_dir}/span_no_exceptions/CMakeLists.txt" _original)
string(REPLACE " UNITS " " " _planted "${_original}")
if(_planted STREQUAL _original)
    message(FATAL_ERROR
        "span_no_exceptions has no ' UNITS ' in its OFF list: choose another "
        "fixture and module for the planted defect")
endif()
file(WRITE "${_work}/CMakeLists.txt" "${_planted}")
_check_fixture("${_work}/CMakeLists.txt" "${_modules}" "${_edges}" _missing _listed)
if(NOT "UNITS needs EXPECTED" IN_LIST _missing)
    message(FATAL_ERROR
        "the planted fixture (UNITS removed from the list) reported "
        "'${_missing}', not 'UNITS needs EXPECTED'")
endif()
file(REMOVE_RECURSE "${_work}")
