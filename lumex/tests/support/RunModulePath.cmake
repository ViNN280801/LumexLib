# Exercise the real executable lookup from a long, non-ASCII path. Keep
# the working directory distinct so a fallback to getcwd cannot pass.
cmake_minimum_required(VERSION 3.16)
string(RANDOM LENGTH 12 _suffix)
set(_root "${CMAKE_CURRENT_BINARY_DIR}/module-path-${_suffix}")
string(REPEAT "x" 135 _part)
set(_dir "${_root}/${_part}/${_part}/Пример")
get_filename_component(_name "${EXE}" NAME)
file(COPY "${EXE}" DESTINATION "${_dir}")
file(RENAME "${_dir}/${_name}" "${_dir}/Проверка")
execute_process(
    COMMAND "${_dir}/Проверка" "--gtest_filter=${CASE}"
        --gtest_color=no --gtest_repeat=1
    WORKING_DIRECTORY "${_root}"
    RESULT_VARIABLE _status
    OUTPUT_VARIABLE _log
    TIMEOUT 60)
file(REMOVE_RECURSE "${_root}")
if(NOT _status STREQUAL "0" OR NOT _log MATCHES "PASSED  ] 1 test")
    message(FATAL_ERROR "${CASE} (${_status})\n${_log}")
endif()
