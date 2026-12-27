// The protocol below was intentionally altered (names, codes, constants,
// strings) for NDA reasons; it does not describe any real device.
//
// Device C (lumex/tests/core/protocol/devices/device_c): every row of every
// layer as a whole message. The sample request and reply of each row
// encode with the header and the key, the run-time index finds the row the
// header wrote with its fields right after the header, and dispatch hands
// the message back to the same row.

#include <gtest/gtest.h>

#include "lumex/core/protocol/LumexProtocol"
#include "lumex/tests/core/protocol/devices/LumexProtocolDevicesMessages.hpp"
#include "lumex/tests/core/protocol/devices/device_c/LumexProtocolDeviceC.hpp"

namespace
{
namespace dev = lumex_tests::devices;
namespace dsl = lumex::core::protocol::dsl;
namespace field = lumex::core::protocol::field;
namespace tables = lumex_tests::device_c;
} // namespace

TEST (LumexProtocolDeviceCMessagesTest,
      GivenTheCommandEntries_WhenRead_ThenEveryRowHasItsExpectedTiming)
{
  dev::timings_t const timings = { dev::timeout ("param_set_fa", 400, 3),
                                   dev::timeout ("param_get_f4", 400, 3),
                                   dev::timeout ("param_set_67", 400, 3),
                                   dev::timeout ("param_get_4b", 400, 3),
                                   dev::timeout ("param_set_47", 400, 3),
                                   dev::timeout ("param_get_44", 400, 3),
                                   dev::stream ("stream_dd", 100),
                                   dev::timeout ("write_8e", 400) };
  dev::expect_timings<tables::device_c> (timings);
  dev::expect_timings<tables::device_c_rx> (timings);
  dev::expect_timings<tables::c_i2c> ({});
}

TEST (
    LumexProtocolDeviceCMessagesTest,
    GivenEveryRowOfEveryLayer_WhenItsMessagesAreEncoded_ThenTheIndexAndDispatchFindTheSameRow)
{
  EXPECT_EQ (dev::expect_every_row_message<tables::c_i2c> (),
             dsl::command_count<tables::c_i2c>::value);
  EXPECT_EQ (dev::expect_every_row_message<tables::device_c> (),
             dsl::command_count<tables::device_c>::value);
  EXPECT_EQ (dev::expect_every_row_message<tables::device_c_rx> (),
             dsl::command_count<tables::device_c_rx>::value);
}
