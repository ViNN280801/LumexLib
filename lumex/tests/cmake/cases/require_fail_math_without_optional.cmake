include("${LUMEX_SOURCE_DIR}/lumex/tests/cmake/setup_all_on.cmake")
# utility is off as well, so that its own optional edge (checked first) does not
# stop the run: the edge under test is math -> optional.
set(LUMEX_BUILD_OPTIONAL OFF)
set(LUMEX_BUILD_UTILITY OFF)
include("${LUMEX_SOURCE_DIR}/cmake/LumexModules.cmake")
lumex_check_module_dependencies()
message(FATAL_ERROR "expected lumex_check_module_dependencies to stop")
