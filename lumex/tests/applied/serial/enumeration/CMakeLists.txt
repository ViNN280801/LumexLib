# lumex/tests/applied/serial/enumeration/CMakeLists.txt

# The C++20 suite also checks compile-time string initialization.
# _serial_registration comes from the CMakeLists.txt of the module.
lumex_add_standard_suites(SerialEnumeration
    MODULE serial
    LINK
        lumex::serial
    ${_serial_registration}
)