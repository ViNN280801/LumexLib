# cmake/LumexInstallSources.cmake
#
# The optional parts of the package that are sources, not binaries, under
# share/ (user, 2026-11-05):
#
#   share/examples/<dir>/    lumex/examples/<dir> of every module that is built,
#   share/examples/cmake/    the helper the example directories include,
#   share/benchmarks/<dir>/  benchmarks/<dir> of every module that is built.
#
# Each directory is a project of its own: cmake -S <dir> -B build
# -DLumexLib_DIR=<prefix>/lib/cmake/LumexLib builds it against the installed
# package. No binary of an example or a benchmark is installed, so nothing
# needs a RUNPATH or a DLL copy for them.
#
# The name of a directory decides which module it belongs to: <dir> is
# installed when LUMEX_BUILD_<DIR> is effective (cmake/LumexModules.cmake,
# lumex_effective_on). A directory without such an option stops the configure,
# so a new one cannot be forgotten (cmake.wiring_examples_standalone).
#
# The documentation (share/doc) is installed by the root CMakeLists.txt.

include_guard(GLOBAL)

# lumex_installable_source_dirs(<out> <root>)
#
# The names of the subdirectories of <root> that the options of this build
# select, sorted.
function(lumex_installable_source_dirs out_var root)
    file(GLOB _entries LIST_DIRECTORIES true RELATIVE "${root}" "${root}/*")
    list(SORT _entries)
    set(_selected "")
    foreach(_name IN LISTS _entries)
        if(NOT IS_DIRECTORY "${root}/${_name}")
            continue()
        endif()
        # A directory of helpers (examples/cmake) is not a module.
        if(NOT EXISTS "${root}/${_name}/CMakeLists.txt"
           AND NOT EXISTS "${root}/${_name}/README.md")
            continue()
        endif()
        if(_name STREQUAL "cmake")
            continue()
        endif()
        string(TOUPPER "${_name}" _upper)
        set(_option "LUMEX_BUILD_${_upper}")
        if(NOT DEFINED ${_option})
            message(FATAL_ERROR
                "${root}/${_name} has no option ${_option}: the install rule "
                "decides by the name of the directory (cmake/LumexInstallSources.cmake)")
        endif()
        lumex_effective_on(_on ${_option})
        if(NOT _on)
            continue()
        endif()
        # The transport benchmarks run the dialogue engine against the testing
        # doubles of the transport (root CMakeLists.txt builds them under the
        # same conditions).
        if(root MATCHES "/benchmarks$" AND _name STREQUAL "transport")
            lumex_effective_on(_protocol_on LUMEX_BUILD_PROTOCOL)
            lumex_effective_on(_framing_on LUMEX_BUILD_FRAMING)
            if(NOT _protocol_on OR NOT _framing_on OR NOT LUMEX_TRANSPORT_WITH_TESTING)
                continue()
            endif()
        endif()
        list(APPEND _selected "${_name}")
    endforeach()
    set(${out_var} "${_selected}" PARENT_SCOPE)
endfunction()

# lumex_install_example_sources()
#
# Under LUMEX_INSTALL_EXAMPLES: lumex/examples/<dir> to share/examples/<dir>
# for the modules that are built, with the shared helpers.
function(lumex_install_example_sources)
    set(_root "${LumexLib_SOURCE_DIR}/lumex/examples")
    lumex_installable_source_dirs(_dirs "${_root}")
    foreach(_name IN LISTS _dirs)
        # The udev rules of the transport go to share/LumexLib/udev, where the
        # permission hint of the library names them (applied/transport).
        install(
            DIRECTORY "${_root}/${_name}/"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/examples/${_name}"
            PATTERN "udev" EXCLUDE
        )
    endforeach()
    install(
        DIRECTORY "${LumexLib_SOURCE_DIR}/lumex/examples/cmake/"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/examples/cmake"
    )
    install(
        FILES "${_root}/README.md"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/examples"
    )
endfunction()

# The build, installer and Python tools share a list of paired comparisons.
function(lumex_select_paired_benchmarks out_var)
    set(_root "${LumexLib_SOURCE_DIR}/benchmarks")
    set(_manifest "${_root}/common/modules.txt")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_manifest}")
    file(STRINGS "${_manifest}" _modules)
    if(NOT _modules)
        message(FATAL_ERROR "No paired comparisons in ${_manifest}")
    endif()

    set(_seen "")
    set(_selected "")
    foreach(_name IN LISTS _modules)
        string(TOUPPER "${_name}" _upper)
        if(NOT _name MATCHES "^[a-z][a-z0-9]*(_[a-z][a-z0-9]*)*$" OR
           NOT "LUMEX_BUILD_${_upper}" IN_LIST LUMEX_CORE_MODULE_OPTIONS OR
           _name IN_LIST _seen)
            message(FATAL_ERROR "Invalid or duplicate module '${_name}' in ${_manifest}")
        endif()
        list(APPEND _seen "${_name}")
        lumex_effective_on(_enabled LUMEX_BUILD_${_upper})
        if(_enabled)
            if(NOT EXISTS "${_root}/${_name}/CMakeLists.txt")
                message(FATAL_ERROR "Missing paired comparison in ${_root}/${_name}")
            endif()
            list(APPEND _selected "${_name}")
        endif()
    endforeach()
    set(${out_var} "${_selected}" PARENT_SCOPE)
endfunction()

# lumex_install_benchmark_sources()
#
# LUMEX_INSTALL_BENCHMARKS installs each enabled suite under share/benchmarks.
# Compile probes and the protocol tables they use require a checkout.
function(lumex_install_benchmark_sources)
    set(_root "${LumexLib_SOURCE_DIR}/benchmarks")
    lumex_installable_source_dirs(_dirs "${_root}")
    if(LUMEX_PAIRED_BENCHMARKS)
        install(
            DIRECTORY "${_root}/common/"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/benchmarks/common"
            PATTERN "__pycache__" EXCLUDE
        )
    endif()
    foreach(_name IN LISTS _dirs)
        if(EXISTS "${_root}/${_name}/CMakeLists.txt")
            install(
                DIRECTORY "${_root}/${_name}/"
                DESTINATION "${CMAKE_INSTALL_DATADIR}/benchmarks/${_name}"
                PATTERN "compile_time.*" EXCLUDE
                PATTERN "bench_protocol_fields.hpp" EXCLUDE
                PATTERN "bench_protocol_table.hpp" EXCLUDE
                PATTERN "__pycache__" EXCLUDE
            )
            # Both guides link to compile measurements stored alongside the runtime results.
            if(_name STREQUAL "fmt" OR _name STREQUAL "protocol")
                install(
                    FILES "${_root}/${_name}/results/compile_time.csv"
                    DESTINATION "${CMAKE_INSTALL_DATADIR}/benchmarks/${_name}/results"
                )
            endif()
        else()
            # A suite without a standalone project ships its guide and recorded results.
            install(
                FILES "${_root}/${_name}/README.md"
                DESTINATION "${CMAKE_INSTALL_DATADIR}/benchmarks/${_name}"
            )
            install(
                DIRECTORY "${_root}/${_name}/results/"
                DESTINATION "${CMAKE_INSTALL_DATADIR}/benchmarks/${_name}/results"
            )
        endif()
    endforeach()
    install(
        FILES "${_root}/README.md"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/benchmarks"
    )
endfunction()
