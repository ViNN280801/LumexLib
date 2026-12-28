#include <algorithm>

#include <gtest/gtest.h>

#include "LumexProfileReference.hpp"
#include "LumexSensorWire.hpp"

namespace
{
using namespace lumex_sensor_test;
using frames_t = lumex_profile_test::frames_t;
bool
oracle (frames_t const &observed, std::size_t actions, std::size_t starts)
{
  return observed == lumex_profile_test::revision_a () && actions == 3
         && starts == 1;
}
TEST (OperationCases, IndependentWireAndActionOracleRejectsMutations)
{
  for (int defect = 0; defect < 4; ++defect)
    {
      tt::operation_dispatch device (model (2));
      auto encode = encoder (2);
      frames_t result;
      auto collect = [&] (bytes_t const &bytes) { result.push_back (bytes); };
      device.submit (0, 1, "VERSION", encode);
      device.advance_to (1, collect);
      device.submit (2, 2, "READ", encode);
      device.advance_to (3, collect);
      std::size_t starts = 0;
      auto effect = [&] (tt::indexed_operation_t const &op, phase part)
        {
          if (part == phase::acknowledgement)
            ++starts;
          return encode (op, part);
        };
      device.submit (4, 3, "START", effect);
      device.submit (4, 3, "START", effect);
      // Simulate a device repeating the side effect for the same action id.
      if (defect == 3)
        (void)effect (model (2).at ("START"), phase::acknowledgement);
      device.advance_to (6, collect);
      ASSERT_EQ (4u, result.size ());
      if (defect == 1)
        {
          std::swap (result[1][5], result[1][6]);
          result[1]
              = frame (bytes_t (result[1].begin () + 1, result[1].end () - 1));
        }
      if (defect == 2)
        std::swap (result[2], result[3]);
      EXPECT_EQ (defect == 0, oracle (result, device.actions (), starts));
    }
}
}
