#include <iostream>
#include <string>

#if defined(LUMEX_TEST_EXPECT_HID) && LUMEX_TEST_EXPECT_HID
#if !defined(LUMEX_TRANSPORT_WITH_HID) || LUMEX_TRANSPORT_WITH_HID != 1
#error "The transport target must enable HID"
#endif
#include <hidapi.h>
#elif defined(LUMEX_TEST_EXPECT_HID) && defined(LUMEX_TRANSPORT_WITH_HID)
#error "The transport target must omit the HID definition"
#endif

#if defined(LUMEX_TEST_EXPECT_HID)
#include "lumex/applied/transport/LumexTransport"
#endif
#include "lumex/core/fmt/LumexFormat"
#include "lumex/core/string/LumexString"
#include "lumex/core/unicode/LumexUnicode"

#include "lumex/xml/LumexXml"

int
main ()
{
  using lumex::core::fmt::format;
  using lumex::core::string::utility::stringify;

#if defined(LUMEX_TEST_EXPECT_HID) && LUMEX_TEST_EXPECT_HID
  // Pull the backend into the link without opening or enumerating devices.
  if (hid_version () == nullptr)
    {
      std::cerr << "hidapi version unavailable\n";
      return 5;
    }
#endif

  std::string const text = format ("{} {}", "conan", 1);
  if (text != "conan 1")
    {
      std::cerr << "format: '" << text << "'\n";
      return 1;
    }

  std::string const joined = stringify (1);
  if (joined != "1")
    {
      std::cerr << "stringify: '" << joined << "'\n";
      return 2;
    }

  if (lumex::core::unicode::convert::to_utf8 (
          lumex::core::unicode::convert::to_wide ("\xC3\xA9"))
      != "\xC3\xA9")
    {
      std::cerr << "unicode round trip failed\n";
      return 4;
    }

  lumex::xml::document::XmlDocument document;
  if (!document.load_string ("<root/>"))
    {
      std::cerr << "xml load_string failed\n";
      return 3;
    }

  std::cout << text << "\nstringify " << joined << "\nxml document ok\n";
  return 0;
}
