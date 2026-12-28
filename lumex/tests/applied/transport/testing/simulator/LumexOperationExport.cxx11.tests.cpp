// Feed an actual analysis into the export decision and verify a fresh client.
#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "LumexSensorRecognition.hpp"
#include "lumex/applied/transport/testing/LumexRegressionExport.hpp"

namespace
{
using namespace lumex_sensor_test;
using message_t = lumex::applied::transport::datagram::message_t;

tt::exchange_trace_t
recording (unsigned polls)
{
  tt::exchange_options_t options;
  options.copy_payload = true;
  tt::exchange_recorder recorder (tt::exchange_medium::datagram, options);
  EXPECT_TRUE (recorder.record (0, 1, kind::open));
  for (unsigned i = 0; i < polls; ++i)
    EXPECT_TRUE (recorder.record (1, 1, kind::write, bytes_t{ 2, 1, 1 }));
  for (unsigned i = 0; i < polls; ++i)
    EXPECT_TRUE (
        recorder.record (2, 1, kind::read, bytes_t{ 5, 1, 1, 0, 2, 4 }));
  EXPECT_TRUE (recorder.record (3, 1, kind::close));
  return recorder.snapshot ();
}

struct client_t
{
  bool broken;
  unsigned &runs;

  void
  operator() (tt::paced_replay &replay, tt::virtual_clock &clock,
              std::vector<std::uint64_t> const &) const
  {
    ++runs;
    asio::io_context context;
    auto device = replay.make_datagram (context.get_executor ());
    message_t query;
    query.payload = broken ? bytes_t{ 2, 1, 2 } : bytes_t{ 2, 1, 1 };
    bool done = false;
    device.async_open (
        [&] (std::error_code ec)
          {
            ASSERT_FALSE (ec);
            device.async_send (
                query,
                [&] (std::error_code error)
                  {
                    if (broken)
                      {
                        EXPECT_EQ (std::errc::protocol_error, error);
                        done = true;
                        return;
                      }
                    ASSERT_FALSE (error);
                    device.async_receive (
                        [&] (std::error_code read, message_t reply)
                          {
                            EXPECT_FALSE (read);
                            EXPECT_EQ ((bytes_t{ 5, 1, 1, 0, 2, 4 }),
                                       reply.payload);
                            done = true;
                          });
                  });
          });
    EXPECT_TRUE (tt::run_until (
        context, clock, [&] { return done; }, std::chrono::milliseconds (1)));
    device.close ();
    if (context.stopped ())
      context.restart ();
    context.poll ();
  }
};

std::string
fixture (tt::exchange_trace_t const &trace, unsigned &runs)
{
  auto const analysis = tt::analyze_operations (trace, model (2), sensor);
  tt::regression_review_t const review{ true, !analysis.incomplete,
                                        !analysis.ambiguous };
  auto approve
      = [] (tt::exchange_event_t const &event) { return event.link == 1; };
  return tt::export_regression (trace, { 1 }, review, approve,
                                client_t{ true, runs },
                                client_t{ false, runs });
}

TEST (LumexOperationExport, GivenCompleteSensorTrace_ThenVerifyBothClients)
{
  unsigned runs = 0;
  auto const output = fixture (recording (1), runs);
  EXPECT_EQ (3u, runs);
  EXPECT_NE (std::string::npos, output.find ("sequence = 2;"));
  EXPECT_NE (std::string::npos, output.find ("offset = 2;"));
  EXPECT_NE (std::string::npos, output.find ("{2, 1, 1ULL}"));
}

TEST (LumexOperationExport,
      GivenAmbiguousOrIncompleteExchange_ThenRefuseBeforeReplay)
{
  unsigned runs = 0;
  auto const duplicate = recording (2);
  ASSERT_TRUE (
      tt::analyze_operations (duplicate, model (2), sensor).ambiguous);
  EXPECT_THROW (fixture (duplicate, runs), std::invalid_argument);
  auto incomplete = recording (1);
  incomplete.events[2].bytes = { 5, 1, 1, 0, 2, 6 };
  ASSERT_TRUE (
      tt::analyze_operations (incomplete, model (2), sensor).incomplete);
  EXPECT_THROW (fixture (incomplete, runs), std::invalid_argument);
  EXPECT_EQ (0u, runs);
}
} // namespace
