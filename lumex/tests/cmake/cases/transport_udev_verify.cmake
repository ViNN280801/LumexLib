# Check the templates without installing rules or changing a device. Probe
# the command instead of guessing the feature set of a distribution build.
find_program(_udevadm udevadm)
if(NOT _udevadm)
    message("LUMEX_UDEV_SKIP: udevadm is unavailable")
    return()
endif()

execute_process(COMMAND "${_udevadm}" --help
    RESULT_VARIABLE _status OUTPUT_VARIABLE _help ERROR_VARIABLE _error)
if(NOT _status STREQUAL "0")
    message(FATAL_ERROR "udevadm --help failed (${_status})\n${_error}")
endif()
if(NOT _help MATCHES "(^|\n)[ \t]*verify[ \t]")
    message("LUMEX_UDEV_SKIP: udevadm has no verify command")
    return()
endif()

# The destination machine selects the device groups. The build host need
# not have those groups in its own account database.
set(_rules "${LUMEX_SOURCE_DIR}/lumex/examples/transport/udev")
execute_process(
    COMMAND "${_udevadm}" verify --resolve-names=never
        "${_rules}/70-lumex-uaccess.rules" "${_rules}/99-lumex-serial.rules"
    RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _out
)
if(NOT _status STREQUAL "0")
    message(FATAL_ERROR "udevadm verify failed (${_status})\n${_out}")
endif()
