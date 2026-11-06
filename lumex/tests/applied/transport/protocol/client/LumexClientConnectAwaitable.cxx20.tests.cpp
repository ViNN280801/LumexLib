// async_connect with asio::use_awaitable (C++20, where the toolchain has
// coroutines): the client of a connect, an error thrown as a system_error, and
// the client moved on through co_await.

#include <string>
#include <system_error>

#include <gtest/gtest.h>

#include "lumex/tests/applied/transport/protocol/client/LumexClientWireBench.hpp"

#if defined(ASIO_HAS_CO_AWAIT)
#include "asio/awaitable.hpp"
#include "asio/co_spawn.hpp"
#include "asio/use_awaitable.hpp"
#endif

namespace
{
using namespace lumex_wire_test;
using tables::tower_t;

pr::connect_options_t
bench_options (stream_device_t<tower_t> &bench)
{
  pr::connect_options_t options = pr::connect_options_for<tower_t> ();
  options.client.dialogue.timers = bench.clock.source ();
  return options;
}
} // namespace

TEST (LumexClientConnectAwaitable, Connect_Awaitable)
{
#if defined(ASIO_HAS_CO_AWAIT)
  stream_device_t<tower_t> bench;
  bool ended = false;
  std::string model;
  bool read = false;
  asio::co_spawn (
      bench.context,
      [&] () -> asio::awaitable<void>
        {
          pr::client<tower_t> client = co_await pr::async_connect<tower_t> (
              bench.context.get_executor (), bench.endpoint (),
              bench_options (bench), asio::use_awaitable);
          model = client.identity ()->model;
          (void)co_await client.STATUS (asio::use_awaitable);
          read = true;
          ended = true;
        },
      asio::detached);
  ASSERT_TRUE (bench.run_until ([&] () { return ended; }));
  EXPECT_EQ (model, "Tower-7");
  EXPECT_TRUE (read);
#else
  GTEST_SKIP () << "the toolchain has no coroutines (ASIO_HAS_CO_AWAIT)";
#endif
}

TEST (LumexClientConnectAwaitable, Connect_AwaitableFailure)
{
#if defined(ASIO_HAS_CO_AWAIT)
  stream_device_t<tower_t> bench;
  bench.mock->control.fail_open (
      std::make_error_code (std::errc::no_such_device));
  bool ended = false;
  std::error_code failure;
  asio::co_spawn (
      bench.context,
      [&] () -> asio::awaitable<void>
        {
          try
            {
              pr::client<tower_t> client
                  = co_await pr::async_connect<tower_t> (
                      bench.context.get_executor (), bench.endpoint (),
                      bench_options (bench), asio::use_awaitable);
            }
          catch (std::system_error const &error)
            {
              failure = error.code ();
            }
          ended = true;
        },
      asio::detached);
  ASSERT_TRUE (bench.run_until ([&] () { return ended; }));
  EXPECT_EQ (failure, std::errc::no_such_device);
#else
  GTEST_SKIP () << "the toolchain has no coroutines (ASIO_HAS_CO_AWAIT)";
#endif
}
