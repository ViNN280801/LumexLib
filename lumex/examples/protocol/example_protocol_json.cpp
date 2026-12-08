// A protocol table that is not written in C++: lamp.protocol.json describes
// the invented stage lamp of the other protocol examples (its enumerations,
// its layouts, its seven rows, the dialogue, the identity and two layers with
// their wires), and lumex_protocol_generate (CMakeLists.txt) turns it into the
// header lamp.protocol.json.hpp at build time. The generator checks the file
// first: a mistake in it (a typo in an option, a key twice, a state that is no
// value of the enumeration) is a line with the file, the line and the column,
// not an error of the C++ compiler. The program then does what the program of
// example_protocol_client.cpp does with the table that is written by hand:
// prints the table as its export tells it, connects to a simulated lamp over
// loopback TCP and calls the rows by the names of their fields.
#include <iostream>

#include "example_protocol_described.hpp"

#if defined(LUMEX_TRANSPORT_WITH_PROTOCOL)                                    \
    && defined(LUMEX_TRANSPORT_WITH_TESTING)
// The header lumex_protocol_generate wrote from lamp.protocol.json.
#include "lamp.protocol.json.hpp"

namespace
{
/// The layers and the enumerations of the described lamp, as the shared code
/// reads them.
struct lamp_t
{
  using protocol = lamp_json::lamp_binary;
  using run_state = lamp_json::run_state;
  using state = lamp_json::state;
};
} // namespace

int
main ()
{
  return described::walk<lamp_t> ("JSON", "lamp.protocol.json");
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
