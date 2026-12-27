# lumex/tests/applied/serial/port/CMakeLists.txt

# _serial_registration comes from the CMakeLists.txt of the module.
lumex_add_standard_suites(SerialPort
    MODULE serial
    STANDARDS 11
    LINK
        lumex::serial
    ${_serial_registration}
)