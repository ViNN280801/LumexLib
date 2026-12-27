# Run the real driver against tiny script fixtures. No compiler, emulator
# or crashing library is needed to exercise the signal and exit paths.
cmake_minimum_required(VERSION 3.16)
file(COPY "${RUNNER}" DESTINATION "${WORK_DIR}")
file(WRITE "${WORK_DIR}/launch.sh" [=[
echo "launcher: $1"
exec "$1"
]=])

function(check_run fixture result pattern)
    set(_dir "${WORK_DIR}/${fixture}")
    file(MAKE_DIRECTORY "${_dir}")
    file(WRITE "${_dir}/CMakeLists.txt" [=[
cmake_minimum_required(VERSION 3.16)
project(Diagnostics NONE)
get_filename_component(_case "${CMAKE_CURRENT_SOURCE_DIR}" NAME)
file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/${_case}_consumer"
    DESTINATION "${CMAKE_CURRENT_BINARY_DIR}"
    FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
]=])
    file(WRITE "${_dir}/${fixture}_consumer" [=[#!/bin/sh
test -z "${LD_LIBRARY_PATH+x}" || exit 90
echo "fixture output" >&2
if [ "$FIXTURE_RESULT" = abort ]; then
    ulimit -c 0 || exit 91
    kill -ABRT "$$"
fi
exit "$FIXTURE_RESULT"
]=])
    set(ENV{FIXTURE_RESULT} "${result}")
    set(ENV{LD_LIBRARY_PATH} "${WORK_DIR}/empty")
    execute_process(
        COMMAND "${CMAKE_COMMAND}"
            "-DGENERATOR=${GENERATOR}" "-DCASE=${fixture}"
            "-DLUMEX_SOURCE_DIR=${WORK_DIR}" "-DWORK_DIR=${WORK_DIR}"
            "-DCXX_COMPILER=unused" "-DRUN_PREFIX=/bin/sh;${WORK_DIR}/launch.sh"
            -P "${WORK_DIR}/run_consumer.cmake"
        RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _out
    )
    if(_rc STREQUAL "0" OR NOT _out MATCHES "${pattern}"
       OR NOT _out MATCHES "launcher:" OR NOT _out MATCHES "fixture output")
        message(FATAL_ERROR "${fixture} (${result}) expected ${pattern}\n${_out}")
    endif()
    if(fixture STREQUAL "reflection_umbrella" AND result STREQUAL "2")
        if(NOT _out MATCHES "LUMEX_WITH_FIELD_REFLECTION")
            message(FATAL_ERROR "missing field reflection hint\n${_out}")
        endif()
    elseif(_out MATCHES "LUMEX_WITH_FIELD_REFLECTION")
        message(FATAL_ERROR "unrelated field reflection hint\n${_out}")
    endif()
endfunction()

check_run(probe abort "[Aa]bort")
check_run(probe 2 "executable exited with 2")
check_run(reflection_umbrella 1 "executable exited with 1")
check_run(reflection_umbrella 2 "executable exited with 2")
