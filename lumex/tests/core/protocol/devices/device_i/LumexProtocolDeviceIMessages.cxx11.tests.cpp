// The protocol below was intentionally altered (names, codes, constants,
// strings) for NDA reasons; it does not describe any real device.
//
// Device I (lumex/tests/core/protocol/devices/device_i): every row of every
// layer as a whole message. The sample request and reply of each row
// encode with the header and the key, the run-time index finds the row the
// header wrote with its fields right after the header, and dispatch hands
// the message back to the same row.

#include <gtest/gtest.h>

#include "lumex/core/protocol/LumexProtocol"
#include "lumex/tests/core/protocol/devices/LumexProtocolDevicesMessages.hpp"
#include "lumex/tests/core/protocol/devices/device_i/LumexProtocolDeviceITable.hpp"

namespace
{
namespace dev = lumex_tests::devices;
namespace dsl = lumex::core::protocol::dsl;
namespace field = lumex::core::protocol::field;
namespace tables = lumex_tests::tables_i;
} // namespace

TEST (LumexProtocolDeviceIMessagesTest,
      GivenTheCommandEntries_WhenRead_ThenEveryRowHasItsExpectedTiming)
{
  dev::expect_timings<tables::device_i> (
      { dev::timeout ("query_ad", 1200, 2), dev::stream ("report_65", 1000),
        dev::stream ("event_27", 250), dev::stream ("debug_99", 600) });
  dev::expect_timings<tables::alt_i> ({});
}

TEST (
    LumexProtocolDeviceIMessagesTest,
    GivenEveryRowOfEveryLayer_WhenItsMessagesAreEncoded_ThenTheIndexAndDispatchFindTheSameRow)
{
  EXPECT_EQ (dev::expect_every_row_message<tables::device_i> (),
             dsl::command_count<tables::device_i>::value);
  EXPECT_EQ (dev::expect_every_row_message<tables::alt_i> (),
             dsl::command_count<tables::alt_i>::value);
}
