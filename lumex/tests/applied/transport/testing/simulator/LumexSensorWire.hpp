#ifndef LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_SIMULATOR_SENSOR_WIRE_HPP
#define LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_SIMULATOR_SENSOR_WIRE_HPP
#include "LumexSensor.hpp"
#include "lumex/applied/transport/testing/simulator/LumexOperationDispatch.hpp"
namespace lumex_sensor_test
{
inline bytes_t
frame (bytes_t body)
{
  auto const check = lumex::core::framing::stage::sum8::compute (
      { body.data (), body.size () });
  body.insert (body.begin (), static_cast<std::uint8_t> (body.size () + 1));
  body.push_back (check);
  return body;
}

/// Unit 1 and the counter come from the instrument, not the protocol DSL.
inline tt::operation_dispatch::encoder_t
encoder (unsigned revision, std::uint8_t value = 25)
{
  return [revision, value] (tt::indexed_operation_t const &op, phase part)
    {
      auto key = static_cast<std::uint8_t> (op.row->key.integer);
      if (part == phase::refusal)
        return frame ({ key, 1, 1 });
      if (part == phase::acknowledgement)
        return frame ({ key, 2, 0 });
      if (part == phase::busy)
        return frame ({ key, 4, 0 });
      if (part == phase::completion)
        return frame ({ key, 3, 0, value });
      if (op.rule.row == "VERSION")
        return frame ({ key, 1, 0, static_cast<std::uint8_t> (revision) });
      if (op.rule.row == "READ")
        return frame ({ key, 1, 0, 1, value,
                        static_cast<std::uint8_t> (revision == 2 ? 9 : 13) });
      throw std::invalid_argument ("unknown reply");
    };
}
}
#endif
