# lumex/tests/applied/serial/probe/CMakeLists.txt

# _serial_registration comes from the CMakeLists.txt of the module.
lumex_add_standard_suites(SerialProbe
    MODULE serial
    STANDARDS 11
    LINK
        lumex::serial
    ${_serial_registration}
)
add_subdirectory(detail)
