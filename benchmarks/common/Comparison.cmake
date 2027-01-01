# The third argument, when present, is the Boost header the comparison needs.
function(lumex_comparison module component)
    set(_library lumex::${module})
    if(module STREQUAL "generators")
        set(_library lumex::number_generator)
    endif()
    if(NOT TARGET ${_library})
        message(FATAL_ERROR "The package does not provide ${_library}")
    endif()
    if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR AND
       NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "Choose the type of build." FORCE)
    endif()

    if(ARGC GREATER 2)
        if(LUMEX_BENCH_BOOST_INCLUDE_DIR)
            set(_boost "${LUMEX_BENCH_BOOST_INCLUDE_DIR}")
        else()
            find_path(_boost_${module} "${ARGV2}" HINTS ENV BOOST_ROOT PATH_SUFFIXES include)
            set(_boost "${_boost_${module}}")
        endif()
        if(NOT EXISTS "${_boost}/${ARGV2}")
            message(STATUS "Skipping ${module} comparison: set LUMEX_BENCH_BOOST_INCLUDE_DIR to the directory containing ${ARGV2}")
            return()
        endif()
    endif()

    set(_target Lumex${component}Bench)
    add_executable(${_target} bench_${module}.cpp)
    target_compile_definitions(${_target} PRIVATE
        "LUMEX_BENCH_TOOLCHAIN=\"${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION} $<CONFIG>\"")
    target_link_libraries(${_target} PRIVATE ${_library})
    target_include_directories(${_target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/..")
    if(ARGC GREATER 2)
        target_include_directories(${_target} SYSTEM PRIVATE "${_boost}")
    endif()
    set_target_properties(${_target} PROPERTIES
        CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    if(MSVC)
        target_compile_options(${_target} PRIVATE /utf-8)
    endif()

    find_package(Python3 3.8 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_custom_target(Lumex${component}BenchmarkRun
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../common/run_benchmark.py"
                    "${module}" --build-dir "${CMAKE_BINARY_DIR}" --config "$<CONFIG>"
                    --out-dir "${CMAKE_BINARY_DIR}/${module}_benchmark"
            DEPENDS ${_target}
            VERBATIM USES_TERMINAL)
    endif()
endfunction()
