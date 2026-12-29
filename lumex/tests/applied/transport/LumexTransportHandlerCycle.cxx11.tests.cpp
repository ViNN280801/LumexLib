// A pending mock operation or TCP open can form a reference cycle. The
// implementation holds the handler, the handler captures the client, and
// the client owns the transport. Each scenario lets the implementation
// take the handler before releasing the last external client reference.
//
// Shutdown must destroy the handler uncalled and release the client.
// Outstanding work on the handler's executor used to block context
// destruction. H0 and H5 use the default executor as controls. A watchdog
// gives both destructors five seconds to return. On timeout it detaches
// the worker. CTest runs each case in a separate process.

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/datagram/LumexMessageTransport.hpp"
#include "lumex/applied/transport/detail/LumexAsio.hpp"
#include "lumex/applied/transport/detail/LumexHandlerKeeper.hpp"
#include "lumex/applied/transport/net/LumexNetTransports.hpp"
#include "lumex/applied/transport/stream/LumexByteStream.hpp"
#include "lumex/applied/transport/stream/LumexIoRunner.hpp"
#include "lumex/applied/transport/testing/LumexMockDatagram.hpp"
#include "lumex/applied/transport/testing/LumexMockStream.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"

namespace
{
namespace tr = lumex::applied::transport;

// True when `scenario` ends within `timeout`; otherwise its thread is left
// behind (the process ends it at exit).
bool
finishes_within (std::function<void ()> const &scenario,
                 std::chrono::seconds timeout)
{
  std::shared_ptr<std::promise<void>> const done
      = std::make_shared<std::promise<void>> ();
  std::future<void> ended = done->get_future ();
  std::thread worker (
      [scenario, done] ()
        {
          scenario ();
          done->set_value ();
        });
  if (ended.wait_for (timeout) == std::future_status::ready)
    {
      worker.join ();
      return true;
    }
  worker.detach ();
  return false;
}

// Waits until the strand of `impl` ran what was posted before: the operation
// then sits in the implementation, not in the queue of the runner. (A step
// still queued would die with the runner's io_context and drop the last
// owner there, and the stream would then post its close to a destroyed
// strand: a defect of the test, not of the transport.)
template <typename Impl>
void
reach_the_device (std::shared_ptr<Impl> const &impl)
{
  std::shared_ptr<std::promise<void>> const reached
      = std::make_shared<std::promise<void>> ();
  std::future<void> done = reached->get_future ();
  asio::post (impl->strand (), [reached] () { reached->set_value (); });
  done.wait ();
}

// What a scenario leaves behind to look at once everything is destroyed.
struct cycle_probe
{
  cycle_probe ()
      : reached (false), calls (std::make_shared<std::atomic<int>> (0))
  {
  }

  // The scenario ran to its end (it did not stop at a failed open).
  bool reached;
  // The owner the handler captured.
  std::weak_ptr<void> owner;
  // How many times the handler ran.
  std::shared_ptr<std::atomic<int>> calls;
};

struct stream_client
{
  tr::testing::mock_stream mock;
  std::vector<std::uint8_t> buffer;
};

struct datagram_client
{
  tr::testing::mock_datagram mock;
};

struct tcp_client
{
  tr::stream::byte_stream stream;
};

enum class binding
{
  none,
  runner_strand,
  other_context
};

// A pending mock read whose handler keeps its owner.
cycle_probe
mock_read_cycle (binding how)
{
  cycle_probe probe;
  std::unique_ptr<asio::io_context> other (new asio::io_context);
  std::unique_ptr<tr::stream::io_runner> runner (
      new tr::stream::io_runner (1));
  stream_client made
      = { tr::testing::make_mock_stream (runner->get_executor (), "cycle"),
          std::vector<std::uint8_t> (3) };
  std::shared_ptr<stream_client> client
      = std::make_shared<stream_client> (std::move (made));
  if (!client->mock.stream.open (tr::deadline_t (2000)).has_value ())
    return probe;
  probe.owner = client;
  {
    std::shared_ptr<std::atomic<int>> const calls = probe.calls;
    std::function<void (std::error_code, std::size_t)> const keep_owner
        = [client, calls] (std::error_code, std::size_t) { ++*calls; };
    tr::mutable_bytes_t const buffer (client->buffer);
    if (how == binding::none)
      client->mock.stream.async_read_some (buffer, keep_owner);
    else if (how == binding::runner_strand)
      client->mock.stream.async_read_some (
          buffer,
          asio::bind_executor (asio::make_strand (runner->get_executor ()),
                               keep_owner));
    else
      client->mock.stream.async_read_some (
          buffer, asio::bind_executor (other->get_executor (), keep_owner));
    reach_the_device (client->mock.stream.impl ());
  }
  client.reset ();
  runner->stop ();
  runner.reset ();
  other.reset ();
  probe.reached = true;
  return probe;
}

// A pending mock receive whose handler keeps its owner.
cycle_probe
mock_receive_cycle (binding how)
{
  cycle_probe probe;
  std::unique_ptr<asio::io_context> other (new asio::io_context);
  std::unique_ptr<tr::stream::io_runner> runner (
      new tr::stream::io_runner (1));
  datagram_client made
      = { tr::testing::make_mock_datagram (runner->get_executor (), "cycle") };
  std::shared_ptr<datagram_client> client
      = std::make_shared<datagram_client> (std::move (made));
  if (!client->mock.transport.open (tr::deadline_t (2000)).has_value ())
    return probe;
  probe.owner = client;
  {
    std::shared_ptr<std::atomic<int>> const calls = probe.calls;
    std::function<void (std::error_code, tr::datagram::message_t)> const
        keep_owner
        = [client, calls] (std::error_code, tr::datagram::message_t)
      { ++*calls; };
    if (how == binding::none)
      client->mock.transport.async_receive (keep_owner);
    else if (how == binding::runner_strand)
      client->mock.transport.async_receive (asio::bind_executor (
          asio::make_strand (runner->get_executor ()), keep_owner));
    else
      client->mock.transport.async_receive (
          asio::bind_executor (other->get_executor (), keep_owner));
    reach_the_device (client->mock.transport.impl ());
  }
  client.reset ();
  runner->stop ();
  runner.reset ();
  other.reset ();
  probe.reached = true;
  return probe;
}

// An open the mock holds (hold_next_open) whose handler keeps its owner: the
// handler waits in the pending open of the implementation.
cycle_probe
mock_open_cycle (binding how)
{
  cycle_probe probe;
  std::unique_ptr<asio::io_context> other (new asio::io_context);
  std::unique_ptr<tr::stream::io_runner> runner (
      new tr::stream::io_runner (1));
  stream_client made
      = { tr::testing::make_mock_stream (runner->get_executor (), "cycle"),
          std::vector<std::uint8_t> (3) };
  std::shared_ptr<stream_client> client
      = std::make_shared<stream_client> (std::move (made));
  client->mock.control.hold_next_open ();
  probe.owner = client;
  {
    std::shared_ptr<std::atomic<int>> const calls = probe.calls;
    std::function<void (std::error_code)> const keep_owner
        = [client, calls] (std::error_code) { ++*calls; };
    if (how == binding::none)
      client->mock.stream.async_open (keep_owner);
    else if (how == binding::runner_strand)
      client->mock.stream.async_open (asio::bind_executor (
          asio::make_strand (runner->get_executor ()), keep_owner));
    else
      client->mock.stream.async_open (
          asio::bind_executor (other->get_executor (), keep_owner));
    reach_the_device (client->mock.stream.impl ());
  }
  client.reset ();
  runner->stop ();
  runner.reset ();
  other.reset ();
  probe.reached = true;
  return probe;
}

// A completion already queued on the strand would also release its client
// when the context dies. Check before Asio discards the strand's queue.
class tcp_open_observer final : public tr::detail::handler_keeper
{
public:
  explicit tcp_open_observer (std::weak_ptr<void> const &client)
      : owner_ (client)
  {
  }

  ~tcp_open_observer () override = default;
  tcp_open_observer (tcp_open_observer const &) = delete;
  tcp_open_observer &operator= (tcp_open_observer const &) = delete;
  tcp_open_observer (tcp_open_observer &&) = delete;
  tcp_open_observer &operator= (tcp_open_observer &&) = delete;

  void
  drop_kept_handlers () LUMEX_NOEXCEPT override
  {
    released_ = owner_.expired ();
  }

  bool
  released () const
  {
    return released_;
  }

private:
  std::weak_ptr<void> owner_;
  bool released_ = false;
};

// Only this thread drives the stream's context. Run the posted open once
// so TCP stores the handler and starts the lookup. Even a ready result
// needs another turn of the context before it can reach the stream.
cycle_probe
tcp_open_cycle (binding how)
{
  cycle_probe probe;
  asio::io_context other;
  std::unique_ptr<asio::io_context> context (new asio::io_context);
  tr::net::tcp_options_t options;
  options.host = "127.0.0.1";
  options.port = 9;
  tcp_client made
      = { tr::net::make_tcp_stream (context->get_executor (), options) };
  std::shared_ptr<tcp_client> client
      = std::make_shared<tcp_client> (std::move (made));
  probe.owner = client;
  // Keepers run newest first. Enlist after strand creation but before
  // async_open enlists TCP, so the observer runs just after TCP drops
  // its pending handler.
  auto const observer = std::make_shared<tcp_open_observer> (probe.owner);
  tr::detail::enlist_keeper_with (*context, observer);
  {
    std::shared_ptr<std::atomic<int>> const calls = probe.calls;
    std::function<void (std::error_code)> const keep_owner
        = [client, calls] (std::error_code) { ++*calls; };
    if (how == binding::none)
      client->stream.async_open (keep_owner);
    else if (how == binding::runner_strand)
      client->stream.async_open (asio::bind_executor (
          asio::make_strand (context->get_executor ()), keep_owner));
    else
      client->stream.async_open (
          asio::bind_executor (other.get_executor (), keep_owner));
  }
  bool const started = context->poll_one () == 1 && !context->stopped ();
  client.reset ();
  bool const held = !probe.owner.expired () && probe.calls->load () == 0;
  context->stop ();
  context.reset ();
  probe.reached = started && held && observer->released ();
  return probe;
}

void
expect_it_ends (cycle_probe (*scenario) (binding), binding how)
{
  std::shared_ptr<cycle_probe> const result = std::make_shared<cycle_probe> ();
  bool const ended = finishes_within ([scenario, how, result] ()
                                        { *result = scenario (how); },
                                      std::chrono::seconds (5));
  EXPECT_TRUE (ended) << "the destructors did not return within 5 s";
  if (!ended)
    return;
  EXPECT_TRUE (result->reached) << "the scenario stopped before its end";
  EXPECT_TRUE (result->owner.expired ())
      << "the handler (and the owner it captured) outlived the io_context: "
         "the shutdown did not destroy the handler the implementation kept";
  EXPECT_EQ (result->calls->load (), 0)
      << "the shutdown called a handler it should only destroy";
}
} // namespace

TEST (
    LumexTransportHandlerCycle,
    H0_GivenAMockReadWithoutExecutorKeepingItsOwner_WhenAllIsDestroyed_ThenTheDestructorsReturn)
{
  expect_it_ends (&mock_read_cycle, binding::none);
}

TEST (
    LumexTransportHandlerCycle,
    H1_GivenAMockReadOnARunnerStrandKeepingItsOwner_WhenAllIsDestroyed_ThenTheDestructorsReturn)
{
  expect_it_ends (&mock_read_cycle, binding::runner_strand);
}

TEST (
    LumexTransportHandlerCycle,
    H2_GivenAMockReadOnAnotherContextKeepingItsOwner_WhenAllIsDestroyed_ThenTheDestructorsReturn)
{
  expect_it_ends (&mock_read_cycle, binding::other_context);
}

TEST (
    LumexTransportHandlerCycle,
    H3_GivenAMockReceiveOnARunnerStrandKeepingItsOwner_WhenAllIsDestroyed_ThenTheDestructorsReturn)
{
  expect_it_ends (&mock_receive_cycle, binding::runner_strand);
}

TEST (
    LumexTransportHandlerCycle,
    H4_GivenAMockReceiveOnAnotherContextKeepingItsOwner_WhenAllIsDestroyed_ThenTheDestructorsReturn)
{
  expect_it_ends (&mock_receive_cycle, binding::other_context);
}

TEST (
    LumexTransportHandlerCycle,
    H5_GivenATcpOpenWithoutExecutorKeepingItsOwner_WhenAllIsDestroyed_ThenTheDestructorsReturn)
{
  expect_it_ends (&tcp_open_cycle, binding::none);
}

TEST (
    LumexTransportHandlerCycle,
    H6_GivenATcpOpenOnARunnerStrandKeepingItsOwner_WhenAllIsDestroyed_ThenTheDestructorsReturn)
{
  expect_it_ends (&tcp_open_cycle, binding::runner_strand);
}

TEST (
    LumexTransportHandlerCycle,
    H7_GivenATcpOpenOnAnotherContextKeepingItsOwner_WhenAllIsDestroyed_ThenTheDestructorsReturn)
{
  expect_it_ends (&tcp_open_cycle, binding::other_context);
}

TEST (
    LumexTransportHandlerCycle,
    H8_GivenAHeldMockOpenKeepingItsOwner_WhenAllIsDestroyed_ThenTheHandlerIsDroppedUncalled)
{
  expect_it_ends (&mock_open_cycle, binding::none);
}

TEST (
    LumexTransportHandlerCycle,
    H9_GivenAHeldMockOpenOnAnotherContextKeepingItsOwner_WhenAllIsDestroyed_ThenTheHandlerIsDroppedUncalled)
{
  expect_it_ends (&mock_open_cycle, binding::other_context);
}
