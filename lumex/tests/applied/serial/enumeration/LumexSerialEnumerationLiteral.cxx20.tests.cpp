#include <string>

#include <gtest/gtest.h>

#include "lumex/applied/serial/enumeration/LumexSerialPortEnumeration.hpp"

TEST (LumexSerialEnumerationLiteralTest, EmptyPortIsAvailable)
{
#if defined(__cpp_lib_constexpr_string)                                       \
    && __cpp_lib_constexpr_string >= 201907L                                  \
    && !(defined(__clang__) && defined(__GLIBCXX__))
  namespace enumeration = lumex::applied::serial::enumeration;
  static_assert (
      []
        {
          enumeration::serial_port_info_t port;
          return port.state == enumeration::serial_port_state::available
                 && port.path.empty () && port.system_error.empty ();
        }(),
      "empty port defaults");
  EXPECT_TRUE (enumeration::serial_port_info_t ().friendly_name.empty ());
#else
  GTEST_SKIP () << "Constant evaluation of std::string unavailable";
#endif
}
