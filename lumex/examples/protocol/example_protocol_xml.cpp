// A protocol table that is not written in C++ either: lamp.protocol.xml
// describes the same invented stage lamp as lamp.protocol.json, in XML (one
// element per object, attributes for the scalars, space separated attributes
// for the short lists such as accepted_in="off warming"). The generator reads
// both formats into one model, so the table it writes is the same and the
// program is the same: lumex_protocol_generate (CMakeLists.txt) makes
// lamp.protocol.xml.hpp at build time, the generator reports a mistake of the
// file with the line and the column of its element, and the shared walk
// (example_protocol_described.hpp) prints the table's export, connects to a
// simulated lamp over loopback TCP and calls the rows by the names of their
// fields.
#include <iostream>

#include "example_protocol_described.hpp"

#if defined(LUMEX_TRANSPORT_WITH_PROTOCOL)                                    \
    && defined(LUMEX_TRANSPORT_WITH_TESTING)
// The header lumex_protocol_generate wrote from lamp.protocol.xml.
#include "lamp.protocol.xml.hpp"

namespace
{
/// The layers and the enumerations of the described lamp, as the shared code
/// reads them.
struct lamp_t
{
  using protocol = lamp_xml::lamp_binary;
  using run_state = lamp_xml::run_state;
  using state = lamp_xml::state;
};
} // namespace

int
main ()
{
  return described::walk<lamp_t> ("XML", "lamp.protocol.xml");
}
#else
int
main ()
{
  std::cout << "built without the dialogue layer or the testing support "
               "(LUMEX_BUILD_PROTOCOL, LUMEX_BUILD_FRAMING, "
               "LUMEX_TRANSPORT_WITH_TESTING): nothing to show\n";
  return 0;
}
#endif
