# cmake/LumexBuildInfo.cmake
#
# lumex_write_build_info(<CMakeRoutines utils dir> <source dir> <binary dir>
#                        <python> <output file> <library files...>)
#
# LumexLib-build-info.json (LUMEX_GENERATE_BUILD_INFO): one build report for
# all the shipped libraries. The common part (compiler, flags, standards,
# runtime, optimizations, git state, host, tools) comes once from CMakeRoutines'
# GenerateBuildInfo.py; "libraries" lists, per library, its target (name,
# options, definitions, link libraries, the optimization level its compile
# commands carry) and its binary (size, SHA-256, SHA-512). Of the
# per-target reports of CMakeRoutines only these two sections differ between
# the libraries of one build, so one file holds the same
# information. Written by Scripts/ReleaseTools/write_lumex_build_info.py over
# the finished files, with the context the configure step wrote into
# <binary dir> (<target>-build-info-context.json).
#
# A POST_BUILD step cannot do it: lumex_configure_target runs from the root
# directory for targets of the subdirectories, and add_custom_command (TARGET)
# only accepts a target of the calling directory. So cmake/PublishDistr.cmake
# and cmake/InstallBuildInfo.cmake call this over the files they ship. The
# report can be kept while it lists the same libraries and is newer than
# every library and the requested optimization settings. If generation
# fails, discard the previous report and warn.

include("${CMAKE_CURRENT_LIST_DIR}/LumexSourceRevision.cmake")

# lumex_build_info_python_problem(<out> <found> <version>)
#
# Sets <out> to the reason why LumexLib-build-info.json cannot be written with
# the Python interpreter <found> (a boolean) of version <version>, or to the
# empty string when it can. The report is written by GenerateBuildInfo.py,
# which needs Python 3.8; CMakeRoutines falls back to its CMake-native
# per-target reports (a STATUS line only) and the one report for all the
# libraries is not written, so the root configure says so.
function(lumex_build_info_python_problem out found version)
  if(NOT found)
    set(${out} "no Python 3 interpreter was found" PARENT_SCOPE)
  elseif(version VERSION_LESS "3.8")
    set(${out} "Python ${version} is older than 3.8" PARENT_SCOPE)
  else()
    set(${out} "" PARENT_SCOPE)
  endif()
endfunction()

# Only the specified report belongs to us. Never follow an output symlink
# on write or remove the files and directories around the report.
function(_lumex_discard_build_info output)
  if(IS_SYMLINK "${output}" OR EXISTS "${output}")
    file(REMOVE "${output}")
    if(IS_SYMLINK "${output}" OR EXISTS "${output}")
      message(FATAL_ERROR "LumexBuildInfo: cannot remove stale report ${output}")
    endif()
  endif()
endfunction()

# A removed library (or an older replacement) leaves every timestamp check
# true. Compare the paths the writer actually recorded, ignoring order.
function(_lumex_same_build_info_files output source_dir files result)
  set(${result} FALSE PARENT_SCOPE)
  if(CMAKE_VERSION VERSION_LESS 3.19)
    # Without string(JSON) a fresh report is safer than guessing.
    return()
  endif()
  file(READ "${output}" _text)
  # A checkout can become an archive or regain Git metadata without
  # changing the binary timestamps. An older report may also name a parent.
  string(JSON _available ERROR_VARIABLE _err GET "${_text}" git available)
  if(_err)
    return()
  endif()
  _lumex_source_git_root("${source_dir}" _source)
  if(_available)
    string(JSON _root ERROR_VARIABLE _err GET "${_text}" git toplevel)
    if(_err OR NOT _source OR NOT IS_DIRECTORY "${_root}")
      return()
    endif()
    get_filename_component(_root "${_root}" REALPATH)
    if(NOT _root STREQUAL _source)
      return()
    endif()
  elseif(_source)
    return()
  endif()
  string(JSON _count ERROR_VARIABLE _err LENGTH "${_text}" libraries)
  list(LENGTH files _expected)
  if(_err OR NOT _count EQUAL _expected)
    return()
  endif()
  set(_reported)
  math(EXPR _last "${_count} - 1")
  foreach(_index RANGE 0 ${_last})
    string(JSON _path ERROR_VARIABLE _err GET "${_text}" libraries ${_index} binary path)
    if(_err)
      return()
    endif()
    file(TO_CMAKE_PATH "${_path}" _path)
    list(APPEND _reported "${_path}")
  endforeach()
  list(SORT files)
  list(SORT _reported)
  if("${files}" STREQUAL "${_reported}")
    set(${result} TRUE PARENT_SCOPE)
  endif()
endfunction()

function(lumex_write_build_info utils_dir source_dir binary_dir python output)
  set(_script "${source_dir}/Scripts/ReleaseTools/write_lumex_build_info.py")
  if(NOT python OR NOT EXISTS "${python}")
    _lumex_discard_build_info("${output}")
    message(WARNING "LumexBuildInfo: no Python interpreter; ${output} not written.")
    return()
  endif()
  if(NOT EXISTS "${_script}" OR NOT EXISTS "${utils_dir}/GenerateBuildInfo.py")
    _lumex_discard_build_info("${output}")
    message(WARNING "LumexBuildInfo: ${_script} or ${utils_dir}/GenerateBuildInfo.py is missing; ${output} not written.")
    return()
  endif()
  set(_files)
  set(_current TRUE)
  set(_options "${binary_dir}/LumexLib-build-info-options.txt")
  if(IS_SYMLINK "${output}" OR NOT EXISTS "${output}"
     OR (EXISTS "${_options}" AND "${_options}" IS_NEWER_THAN "${output}"))
    set(_current FALSE)
  endif()
  foreach(_file IN LISTS ARGN)
    # Both the install glob and the Distr copy can include separate symbols.
    # Count the same library names as the Python writer before checking age.
    get_filename_component(_name "${_file}" NAME)
    if(NOT _name MATCHES "^(lib)?Lumex[A-Za-z0-9_]+([.]dll|[.]so([.][0-9]+)*|([.][0-9]+)*[.]dylib)$"
       OR IS_SYMLINK "${_file}" OR IS_DIRECTORY "${_file}" OR NOT EXISTS "${_file}")
      continue()
    endif()
    list(APPEND _files "${_file}")
    # The context files are rewritten by every configure, so their timestamps
    # cannot tell us whether this build changed.
    if(_current AND "${_file}" IS_NEWER_THAN "${output}")
      set(_current FALSE)
    endif()
  endforeach()
  if(_current AND _files)
    _lumex_same_build_info_files("${output}" "${source_dir}" "${_files}" _same)
    if(_same)
      return()
    endif()
  endif()
  _lumex_discard_build_info("${output}")
  if(NOT _files)
    return()
  endif()
  execute_process(
    COMMAND "${python}" "${_script}"
            --utils-dir "${utils_dir}"
            --source-dir "${source_dir}"
            --binary-dir "${binary_dir}"
            --output "${output}"
            ${_files}
    RESULT_VARIABLE _rc
    OUTPUT_VARIABLE _out
    ERROR_VARIABLE _out)
  if(_rc EQUAL 0 AND EXISTS "${output}")
    message(STATUS "LumexBuildInfo: ${output}")
  else()
    _lumex_discard_build_info("${output}")
    message(WARNING "LumexBuildInfo: ${output} not written (${_rc}):\n${_out}")
  endif()
endfunction()
