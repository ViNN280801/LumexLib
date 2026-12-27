#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/applied/serial/probe/LumexSerialProber.hpp"
#include "lumex/applied/serial/resolver/LumexPortProcessResolver.hpp"

namespace resolver = lumex::applied::serial::resolver;
using resolver_t = resolver::port_process_resolver;
static_assert (std::is_empty<resolver_t>::value
                   && std::is_trivially_destructible<resolver_t>::value,
               "port lookup has no per-instance state");
static_assert (!std::is_default_constructible<resolver_t>::value,
               "port lookup uses static functions");
static_assert (
    std::has_virtual_destructor<resolver::system_error_formatter>::value
        && std::has_virtual_destructor<resolver::port_holder_resolver>::value,
    "resolver interfaces support polymorphic destruction");

TEST (LumexSerialSettingsLiteralTest, DefaultsDescribeEightDataBits)
{
  namespace probe = lumex::applied::serial::probe;
  constexpr probe::serial_port_settings_t settings{};
  static_assert (settings.baud_rate == 9600 && settings.data_bits == 8,
                 "line settings");
  static_assert (std::is_trivially_destructible<decltype (settings)>::value,
                 "serial settings");
  EXPECT_EQ (settings.parity, probe::serial_parity::none);
  EXPECT_EQ (settings.stop_bits, probe::serial_stop_bits::one);
  EXPECT_EQ (settings.flow_control, probe::serial_flow_control::none);
}
