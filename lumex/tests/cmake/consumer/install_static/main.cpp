#include "lumex/LumexExport.hpp"

#include <string>

#include "lumex/applied/settings/LumexSettings"
#include "lumex/core/contracts/LumexContracts"
#include "lumex/core/crc/LumexCrc"
#include "lumex/xml/LumexXml"

#define STRINGIFY_IMPL(x) #x
#define STRINGIFY(x) STRINGIFY_IMPL (x)

int
main ()
{
  // Traditional MSVC keeps whitespace between empty expansions. The zero
  // gives both preprocessors a nonempty argument even with no attributes.
  std::string const attributes = STRINGIFY (
      0 LUMEX_API LUMEX_PUBLIC_API LUMEX_UTILITY_API LUMEX_HAZARD_POINTER_API
          LUMEX_CONTRACTS_API LUMEX_INTERPROCESS_API LUMEX_FRAMING_API
              LUMEX_PROTOCOL_API LUMEX_SERIAL_API);
#undef STRINGIFY
#undef STRINGIFY_IMPL
  if (attributes.empty () || attributes.front () != '0'
      || attributes.find_first_not_of (" \t\r\n\f\v", 1) != std::string::npos)
    return 5;

  // Force a reference to the archive storage from a pre-C++17 consumer.
  using lumex::core::crc::parametric::crc16_modbus_spec_t;
  auto const *volatile poly = &crc16_modbus_spec_t::kPoly;
  if (*poly != 0x8005U)
    return 6;
  if (lumex::core::contracts::get_violation_handler () != nullptr)
    return 1;
  if (!LumexSettingsFactory::create (LumexSettingsExtensions::JSON))
    return 2;
  if (!LumexSettingsFactory::create (LumexSettingsExtensions::XML))
    return 3;
  lumex::xml::document::XmlDocument document;
  if (!document.load_string ("<root/>"))
    return 4;
  return 0;
}
