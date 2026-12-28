#ifndef LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_SIMULATOR_SENSOR_HPP
#define LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_SIMULATOR_SENSOR_HPP
#include "lumex/applied/transport/LumexTransport"
#include "lumex/applied/transport/testing/simulator/LumexOperationModel.hpp"
#include "lumex/core/framing/LumexFraming"
namespace lumex_sensor_test
{
namespace tt = lumex::applied::transport::testing;
namespace index = lumex::core::protocol::index;
using phase = tt::operation_phase;
using bytes_t = std::vector<std::uint8_t>;
struct header_t
{
  using lumex_vocabulary
      = lumex::applied::transport::protocol::dialogue::vocabulary_t;
  using key_reader = index::key_at<0, 1>;
};
struct codec_t
{
};
LUMEX_PROTOCOL_LAYOUT (reading_t, (u8_, u8_, u8_), (unit, value, counter));
// clang-format off
#define SENSOR_OPERATIONS(X,X_AS) \
  X (VERSION, 1, "Firmware", (), (), (u8_), ()) \
  X (READ, 2, "Reading", (), (), (reading_t), ()) \
  X (START, 3, "Start", (), (), (two_phase<u8_,u8_>), ())
// clang-format on
LUMEX_PROTOCOL_DEFINE (sensor_t, codec_t, header_t, SENSOR_OPERATIONS);
#undef SENSOR_OPERATIONS
inline std::vector<tt::operation_rule_t>
rules ()
{
  return {
    { "VERSION", 2, 4, { { phase::reply, 1, 1, false } }, true, false, false },
    { "READ", 2, 4, { { phase::reply, 1, 1, false } }, true, false, false },
    { "START",
      2,
      3,
      { { phase::acknowledgement, 1, 1, false },
        { phase::completion, 2, 2, false } },
      true,
      true,
      true },
    { "START",
      4,
      4,
      { { phase::acknowledgement, 1, 1, false },
        { phase::busy, 2, 2, true },
        { phase::completion, 2, 3, false } },
      true,
      true,
      true }
  };
}
inline index::protocol_index_t const &
table ()
{
  return *index::protocol_index<sensor_t> ();
}
inline tt::operation_model_t
model (unsigned revision)
{
  return tt::validate_operations (table (), revision, rules ());
}
}
#endif
