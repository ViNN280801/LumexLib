// The replies and requests of the generated client read by the names of their
// fields, and the NAK of an ack_nak row: the value of a layout reply by name,
// the request a simulator handler gets by name, call_error_t with the value
// the device refused with, and the three-argument handler of an ack_nak row.
// An invented stage lamp; no real device, its names, codes or values are in
// it.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <future>
#include <ratio>
#include <string>
#include <system_error>
#include <thread>
#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/core/reflection/reflected_enum/LumexReflectedEnum.hpp"
#include "lumex/tests/applied/transport/protocol/client/LumexClientTestSupport.hpp"

namespace
{
using namespace lumex_client_test;

LUMEX_DEFINE_REFLECTED_ENUM (lamp_state, std::uint8_t, (off, 0), (warming, 1),
                             (on, 2))
// The nearest enumerator to 0 is 3: the sample NAK of the simulator carries a
// value that is not a default one.
LUMEX_DEFINE_REFLECTED_ENUM (refusal_reason, std::uint8_t, (busy, 3),
                             (locked, 5))

struct lamp_codec_t
{
};

struct lamp_header_t
{
  using lumex_vocabulary = dialogue::vocabulary_t;
  using key_reader = index::key_at<0, 1>;
  static LUMEX_CONSTEXPR std::size_t key_width = 1;
  template <typename P>
  using dialogue_options
      = dialogue::options<dialogue::default_timeout_ms<150>>;
};

LUMEX_PROTOCOL_LAYOUT (limits_t, (u8_, u8_), (low, high));
LUMEX_PROTOCOL_LAYOUT (status_t,
                       (enum_<u8_, lamp_state>,
                        u16_be_<scale<std::ratio<1, 10>>, unit::percent>,
                        u32_be_, limits_t),
                       (state, brightness, hours, limits));
LUMEX_PROTOCOL_LAYOUT (started_t, (u8_), (channel));
LUMEX_PROTOCOL_LAYOUT (refusal_t, (enum_<u8_, refusal_reason>, u16_be_),
                       (reason, detail));

// clang-format off
#define LAMP_ROWS(X, X_AS) \
  X (STATUS, 0x10, "Read the status", (), (), (status_t), (idempotent)) \
  X (SET_LEVEL, 0x11, "Set the brightness", \
     (u16_be_<scale<std::ratio<1, 10> >, unit::percent>, u8_), \
     (brightness, channel), (status_t), ()) \
  X (START, 0x12, "Start a channel", (u8_), (channel), \
     (ack_nak<started_t, refusal_t>), (retries (2), timeout (100))) \
  X (PARK, 0x13, "Park", (u8_), (channel), (ack_nak<u8_, refusal_t>), ()) \
  X (PING, 0x14, "Liveness", (), (), (u8_), ())
// clang-format on
LUMEX_PROTOCOL_DEFINE (lamp_t, lamp_codec_t, lamp_header_t, LAMP_ROWS);

using lamp_status = pr::reply_of<lamp_t::STATUS_t>;
using bench_t = client_bench_t<lamp_t>;
using thread_t = thread_bench_t<lamp_t>;

lamp_status
make_status ()
{
  lamp_status status;
  status.state () = lamp_state::on;
  status.brightness ().raw = 625;
  status.hours () = 1500;
  status.limits ().low () = 5;
  status.limits ().high () = 95;
  return status;
}

// What a call of an ack_nak row ended with, for the handler of three
// arguments and for the one of two.
struct nak_outcome_t
{
  int calls = 0;
  // How many arguments the handler was called with.
  int given = 0;
  std::error_code error;
  pr::reply_of<lamp_t::START_t> value;
  pr::nak_of<lamp_t::START_t> nak;
};

struct three_t
{
  std::shared_ptr<nak_outcome_t> out;

  void
  operator() (std::error_code error, pr::reply_of<lamp_t::START_t> value,
              pr::nak_of<lamp_t::START_t> nak)
  {
    ++out->calls;
    out->given = 3;
    out->error = error;
    out->value = value;
    out->nak = nak;
  }
};

struct two_t
{
  std::shared_ptr<nak_outcome_t> out;

  void
  operator() (std::error_code error, pr::reply_of<lamp_t::START_t> value)
  {
    ++out->calls;
    out->given = 2;
    out->error = error;
    out->value = value;
  }
};

// A handler that can be called with either the two or the three arguments:
// it is given the two.
struct both_t
{
  std::shared_ptr<nak_outcome_t> out;

  void
  operator() (std::error_code error, pr::reply_of<lamp_t::START_t> value)
  {
    ++out->calls;
    out->given = 2;
    out->error = error;
    out->value = value;
  }

  void
  operator() (std::error_code error, pr::reply_of<lamp_t::START_t> value,
              pr::nak_of<lamp_t::START_t> nak)
  {
    ++out->calls;
    out->given = 3;
    out->error = error;
    out->value = value;
    out->nak = nak;
  }
};

// An error enumeration of another category whose number is that of
// protocol_errc::nak: a comparison by the number alone would take it for the
// NAK.
enum class alien_errc
{
  same_number = static_cast<int> (protocol_errc::nak)
};

class alien_category_t : public std::error_category
{
public:
  char const *
  name () const LUMEX_NOEXCEPT override
  {
    return "alien";
  }

  std::string
  message (int) const override
  {
    return "alien";
  }
};

inline std::error_category const &
alien_category ()
{
  static alien_category_t const category;
  return category;
}

inline std::error_code
make_error_code (alien_errc code)
{
  return std::error_code (static_cast<int> (code), alien_category ());
}

// The generic handler takes either: the two arguments are given.
struct generic_t
{
  std::shared_ptr<nak_outcome_t> out;

  template <typename... Args>
  void
  operator() (std::error_code error, Args &&...)
  {
    ++out->calls;
    out->given = static_cast<int> (sizeof...(Args));
    out->error = error;
  }
};
} // namespace

namespace std
{
template <> struct is_error_code_enum<::alien_errc> : true_type
{
};
} // namespace std

TEST (LumexProtocolClientNames, Client_AReplyIsReadByTheNamesOfItsFields)
{
  thread_t bench;
  bench.device->set_reply<lamp_t::STATUS_t> (make_status ());
  pr::call_result_t<lamp_t::STATUS_t> const status = bench.client->STATUS ();
  ASSERT_TRUE (status.has_value ()) << status.error ().message ();
  EXPECT_EQ (status->state (), lamp_state::on);
  EXPECT_DOUBLE_EQ (status->brightness ().value (), 62.5);
  EXPECT_EQ (status->hours (), 1500u);
  EXPECT_EQ (status->limits ().low (), 5);
  EXPECT_EQ (status->limits ().high (), 95);
  EXPECT_EQ (&status->hours (), &field::get<2> (*status));
}

TEST (LumexProtocolClientNames,
      Client_ARequestIsReadByNameInTheHandlerOfTheSimulator)
{
  thread_t bench;
  std::atomic<int> seen_channel (-1);
  std::atomic<int> seen_raw (-1);
  bench.device->on<lamp_t::SET_LEVEL_t> (
      [&] (layout::request_of<lamp_t::SET_LEVEL_t>::type const &request,
           index::session_context_t &)
        {
          seen_channel = request.channel ();
          seen_raw = request.brightness ().raw;
          lamp_status status = make_status ();
          status.brightness () = request.brightness ();
          status.limits ().high () = request.channel ();
          return status;
        });
  pr::call_result_t<lamp_t::SET_LEVEL_t> const done
      = bench.client->SET_LEVEL (30.5, std::uint8_t (4));
  ASSERT_TRUE (done.has_value ()) << done.error ().message ();
  EXPECT_EQ (seen_channel.load (), 4);
  EXPECT_EQ (seen_raw.load (), 305);
  EXPECT_EQ (done->brightness ().raw, 305);
  EXPECT_EQ (done->limits ().high (), 4);
}

TEST (LumexProtocolClientNames,
      Client_AnAckNakRowGivesTheValueOfTheAckAndNoNakWhenAccepted)
{
  thread_t bench;
  bench.device->on<lamp_t::START_t> (
      [] (layout::request_of<lamp_t::START_t>::type const &request,
          index::session_context_t &)
        {
          pr::reply_of<lamp_t::START_t> started;
          started.channel () = request.channel ();
          return started;
        });
  pr::call_result_t<lamp_t::START_t> const started
      = bench.client->START (std::uint8_t (7));
  ASSERT_TRUE (started.has_value ()) << started.error ().message ();
  EXPECT_EQ (started->channel (), 7);
}

TEST (LumexProtocolClientNames,
      Client_ANakEndsTheSyncCallWithTheValueTheDeviceRefusedWith)
{
  thread_t bench;
  bench.device->refuse<lamp_t::START_t> ();
  pr::call_result_t<lamp_t::START_t> const started
      = bench.client->START (std::uint8_t (7));
  ASSERT_FALSE (started.has_value ());
  EXPECT_EQ (started.error (), protocol_errc::nak);
  EXPECT_TRUE (started.error () == std::error_code (protocol_errc::nak));
  EXPECT_TRUE (std::error_code (protocol_errc::nak) == started.error ());
  EXPECT_FALSE (started.error () != protocol_errc::nak);
  EXPECT_TRUE (started.error () != protocol_errc::timeout);
  EXPECT_EQ (started.error ().nak ().reason (), refusal_reason::busy);
  EXPECT_EQ (started.error ().nak ().detail (), 0);
  EXPECT_EQ (field::get<0> (started.error ().nak ()), refusal_reason::busy);
  EXPECT_TRUE (static_cast<bool> (started.error ()));
  std::error_code const plain = started.error ();
  EXPECT_EQ (plain, protocol_errc::nak);
  EXPECT_EQ (started.error ().message (), plain.message ());
  EXPECT_EQ (&started.error ().category (), &plain.category ());
  // A NAK that ended the exchange after its retries: every attempt was sent
  // and the device counted each NAK.
  EXPECT_EQ (bench.device->statistics ().requests, 3u);
  EXPECT_EQ (bench.client->statistics ().naks, 3u);
}

TEST (LumexProtocolClientNames,
      Client_ANakErrorComparesTheWholeCodeNotItsNumber)
{
  thread_t bench;
  bench.device->refuse<lamp_t::START_t> ();
  pr::call_result_t<lamp_t::START_t> const started
      = bench.client->START (std::uint8_t (7));
  ASSERT_FALSE (started.has_value ());
  // The number of protocol_errc::nak in another category is another error.
  std::error_code const other (static_cast<int> (protocol_errc::nak),
                               std::generic_category ());
  EXPECT_FALSE (started.error () == other);
  EXPECT_TRUE (started.error () != other);
  EXPECT_FALSE (other == started.error ());
  EXPECT_FALSE (started.error () == std::errc::invalid_argument);
  EXPECT_TRUE (started.error () != std::errc::invalid_argument);
  EXPECT_TRUE (started.error () == started.error ());
  EXPECT_FALSE (started.error () == alien_errc::same_number);
  EXPECT_TRUE (started.error () != alien_errc::same_number);
}

TEST (LumexProtocolClientNames, Client_AnErrorThatIsNoNakHasADefaultNak)
{
  thread_t bench;
  bench.device->set_behavior (tr::testing::behavior::silent ());
  pr::call_result_t<lamp_t::PARK_t> const parked
      = bench.client->PARK (std::uint8_t (1), tr::deadline_t (400));
  ASSERT_FALSE (parked.has_value ());
  EXPECT_NE (parked.error (), protocol_errc::nak);
  EXPECT_EQ (parked.error ().nak ().reason (),
             static_cast<refusal_reason> (0));
  EXPECT_EQ (parked.error ().nak ().detail (), 0);
}

TEST (LumexProtocolClientNames, Client_ARowWithoutNakKeepsTheErrorCode)
{
  EXPECT_TRUE ((std::is_same<pr::call_error_t<lamp_t::STATUS_t>,
                             std::error_code>::value));
  EXPECT_TRUE ((
      std::is_same<pr::call_error_t<lamp_t::PING_t>, std::error_code>::value));
  EXPECT_TRUE ((
      std::is_same<pr::call_error_t<lamp_t::START_t>,
                   pr::nak_error_t<field::layout_value_t<refusal_t>>>::value));
  EXPECT_TRUE ((std::is_same<pr::nak_of<lamp_t::START_t>,
                             field::layout_value_t<refusal_t>>::value));
  EXPECT_TRUE ((std::is_same<pr::reply_of<lamp_t::START_t>,
                             field::layout_value_t<started_t>>::value));
  EXPECT_TRUE (
      (std::is_same<
          pr::call_result_t<lamp_t::STATUS_t>,
          lumex::core::expected::result::expected<
              field::layout_value_t<status_t>, std::error_code>>::value));
}

TEST (LumexProtocolClientNames,
      Client_ANakTheDeviceWasToldToRefuseWithIsTheOneTheCallEndsWith)
{
  thread_t bench;
  pr::nak_of<lamp_t::START_t> nak;
  nak.reason () = refusal_reason::locked;
  nak.detail () = 0x1234;
  ASSERT_TRUE (bench.device->refuse_with<lamp_t::START_t> (nak));
  pr::call_result_t<lamp_t::START_t> const started
      = bench.client->START (std::uint8_t (7));
  ASSERT_FALSE (started.has_value ());
  EXPECT_EQ (started.error (), protocol_errc::nak);
  // Not the sample NAK (the nearest enumerator to 0 is busy).
  EXPECT_EQ (started.error ().nak ().reason (), refusal_reason::locked);
  EXPECT_EQ (started.error ().nak ().detail (), 0x1234);
  EXPECT_TRUE (started.error ().nak () == nak);
  EXPECT_EQ (bench.client->statistics ().naks, 3u);
  // Another value, the same value after the mark of any kind, then the
  // sample again with reset_nak, then none.
  nak.detail () = 5;
  ASSERT_TRUE (bench.device->refuse_with<lamp_t::START_t> (nak));
  EXPECT_EQ (bench.client->START (std::uint8_t (7)).error ().nak ().detail (),
             5);
  ASSERT_TRUE (bench.device->refuse<lamp_t::START_t> ());
  pr::call_result_t<lamp_t::START_t> const again
      = bench.client->START (std::uint8_t (7));
  EXPECT_EQ (again.error ().nak ().reason (), refusal_reason::locked);
  EXPECT_EQ (again.error ().nak ().detail (), 5);
  ASSERT_TRUE (bench.device->reset_nak<lamp_t::START_t> ());
  EXPECT_EQ (bench.client->START (std::uint8_t (7)).error ().nak ().reason (),
             refusal_reason::busy);
  ASSERT_TRUE (bench.device->refuse<lamp_t::START_t> (false));
  EXPECT_TRUE (bench.client->START (std::uint8_t (7)).has_value ());
}

TEST (LumexProtocolClientNames,
      Client_ASetNakIsTheOneTheCallEndsWithWhenTheDeviceRefuses)
{
  thread_t bench;
  pr::nak_of<lamp_t::START_t> nak;
  nak.reason () = refusal_reason::locked;
  nak.detail () = 0x0042;
  // set_nak refuses nothing by itself: the call is served.
  ASSERT_TRUE (bench.device->set_nak<lamp_t::START_t> (nak));
  EXPECT_TRUE (bench.client->START (std::uint8_t (7)).has_value ());
  // The refusal that follows (the mark) sends it.
  ASSERT_TRUE (bench.device->refuse<lamp_t::START_t> ());
  pr::call_result_t<lamp_t::START_t> const refused
      = bench.client->START (std::uint8_t (7));
  ASSERT_FALSE (refused.has_value ());
  EXPECT_EQ (refused.error ().nak ().reason (), refusal_reason::locked);
  EXPECT_EQ (refused.error ().nak ().detail (), 0x0042);
}

TEST (LumexProtocolClientNames,
      Client_AHandlerOfThreeArgumentsGetsTheNakTheDeviceWasToldToRefuseWith)
{
  bench_t bench;
  pr::nak_of<lamp_t::START_t> nak;
  nak.reason () = refusal_reason::locked;
  nak.detail () = 0x0102;
  ASSERT_TRUE (bench.device->refuse_with<lamp_t::START_t> (nak));
  std::shared_ptr<nak_outcome_t> const out
      = std::make_shared<nak_outcome_t> ();
  three_t handler = { out };
  bench.client->START (std::uint8_t (2), handler);
  ASSERT_TRUE (bench.run_until ([&] () { return out->calls != 0; }));
  EXPECT_EQ (out->error, protocol_errc::nak);
  EXPECT_EQ (out->nak.reason (), refusal_reason::locked);
  EXPECT_EQ (out->nak.detail (), 0x0102);
}

TEST (LumexProtocolClientNames, Client_ANakOfAFieldRowIsChosenToo)
{
  thread_t bench;
  // PARK: ack_nak<u8_, refusal_t>: the same layout, another row.
  pr::nak_of<lamp_t::PARK_t> nak;
  nak.reason () = refusal_reason::locked;
  nak.detail () = 9;
  ASSERT_TRUE (bench.device->refuse_with<lamp_t::PARK_t> (nak));
  pr::call_result_t<lamp_t::PARK_t> const parked
      = bench.client->PARK (std::uint8_t (1));
  ASSERT_FALSE (parked.has_value ());
  EXPECT_EQ (parked.error ().nak ().reason (), refusal_reason::locked);
  EXPECT_EQ (parked.error ().nak ().detail (), 9);
  // The other row keeps its own NAK.
  ASSERT_TRUE (bench.device->refuse<lamp_t::START_t> ());
  EXPECT_EQ (bench.client->START (std::uint8_t (7)).error ().nak ().reason (),
             refusal_reason::busy);
}

TEST (LumexProtocolClientNames,
      Client_AHandlerOfThreeArgumentsGetsTheNakOfTheRow)
{
  bench_t bench;
  bench.device->refuse<lamp_t::START_t> ();
  std::shared_ptr<nak_outcome_t> const out
      = std::make_shared<nak_outcome_t> ();
  three_t handler = { out };
  bench.client->START (std::uint8_t (2), handler);
  ASSERT_TRUE (bench.run_until ([&] () { return out->calls != 0; }));
  EXPECT_EQ (out->calls, 1);
  EXPECT_EQ (out->error, protocol_errc::nak);
  EXPECT_EQ (out->nak.reason (), refusal_reason::busy);
  EXPECT_EQ (out->value.channel (), 0);
}

TEST (LumexProtocolClientNames,
      Client_AHandlerOfThreeArgumentsGetsADefaultNakWhenAccepted)
{
  bench_t bench;
  bench.device->on<lamp_t::START_t> (
      [] (layout::request_of<lamp_t::START_t>::type const &request,
          index::session_context_t &)
        {
          pr::reply_of<lamp_t::START_t> started;
          started.channel () = request.channel ();
          return started;
        });
  std::shared_ptr<nak_outcome_t> const out
      = std::make_shared<nak_outcome_t> ();
  bench.client->START (std::uint8_t (6), three_t{ out });
  ASSERT_TRUE (bench.run_until ([&] () { return out->calls != 0; }));
  EXPECT_FALSE (out->error) << out->error.message ();
  EXPECT_EQ (out->value.channel (), 6);
  EXPECT_EQ (out->nak.reason (), static_cast<refusal_reason> (0));
}

TEST (LumexProtocolClientNames,
      Client_AHandlerOfTwoArgumentsStillWorksOnAnAckNakRow)
{
  bench_t bench;
  bench.device->refuse<lamp_t::START_t> ();
  std::shared_ptr<nak_outcome_t> const out
      = std::make_shared<nak_outcome_t> ();
  bench.client->START (std::uint8_t (2), two_t{ out });
  ASSERT_TRUE (bench.run_until ([&] () { return out->calls != 0; }));
  EXPECT_EQ (out->error, protocol_errc::nak);
  EXPECT_EQ (out->value.channel (), 0);
}

TEST (LumexProtocolClientNames,
      Client_AHandlerThatTakesAnythingIsGivenTheTwoArguments)
{
  bench_t bench;
  bench.device->refuse<lamp_t::START_t> ();
  std::shared_ptr<nak_outcome_t> const out
      = std::make_shared<nak_outcome_t> ();
  bench.client->START (std::uint8_t (2), generic_t{ out });
  ASSERT_TRUE (bench.run_until ([&] () { return out->calls != 0; }));
  EXPECT_EQ (out->error, protocol_errc::nak);
  // The error and the value (the pack holds the value only): the handler can
  // be called with two arguments, so it is not given the NAK.
  EXPECT_EQ (out->given, 1);
}

TEST (LumexProtocolClientNames,
      Client_AHandlerThatCanBeCalledWithTwoOrThreeArgumentsIsGivenTwo)
{
  bench_t bench;
  bench.device->refuse<lamp_t::START_t> ();
  std::shared_ptr<nak_outcome_t> const out
      = std::make_shared<nak_outcome_t> ();
  bench.client->START (std::uint8_t (2), both_t{ out });
  ASSERT_TRUE (bench.run_until ([&] () { return out->calls != 0; }));
  EXPECT_EQ (out->error, protocol_errc::nak);
  EXPECT_EQ (out->given, 2);
  EXPECT_EQ (out->nak.detail (), 0);
  EXPECT_FALSE ((pr::detail::takes_nak_t<both_t, lamp_t::START_t>::value));
}

TEST (LumexProtocolClientNames, Client_HandlersGetExactlyTheArgumentsTheyTake)
{
  bench_t bench;
  bench.device->refuse<lamp_t::START_t> ();
  std::shared_ptr<nak_outcome_t> const three
      = std::make_shared<nak_outcome_t> ();
  std::shared_ptr<nak_outcome_t> const two
      = std::make_shared<nak_outcome_t> ();
  bench.client->START (std::uint8_t (2), three_t{ three });
  bench.client->START (std::uint8_t (2), two_t{ two });
  ASSERT_TRUE (bench.run_until (
      [&] () { return three->calls != 0 && two->calls != 0; }));
  EXPECT_EQ (three->given, 3);
  EXPECT_EQ (two->given, 2);
}

TEST (LumexProtocolClientNames,
      Client_AFutureOfAnAckNakRowIsTheValueAndTheErrorIsAnException)
{
  thread_t bench;
  bench.device->on<lamp_t::START_t> (
      [] (layout::request_of<lamp_t::START_t>::type const &request,
          index::session_context_t &)
        {
          pr::reply_of<lamp_t::START_t> started;
          started.channel () = request.channel ();
          return started;
        });
  // The token is no handler of three arguments: the completion is the error
  // and the value, so the future holds the value itself.
  std::future<pr::reply_of<lamp_t::START_t>> accepted
      = bench.client->START (std::uint8_t (6), asio::use_future);
  ASSERT_EQ (accepted.wait_for (std::chrono::seconds (20)),
             std::future_status::ready);
  EXPECT_EQ (accepted.get ().channel (), 6);
  bench.device->refuse<lamp_t::START_t> ();
  std::future<pr::reply_of<lamp_t::START_t>> refused
      = bench.client->START (std::uint8_t (6), asio::use_future);
  ASSERT_EQ (refused.wait_for (std::chrono::seconds (20)),
             std::future_status::ready);
  try
    {
      refused.get ();
      FAIL ();
    }
  catch (std::system_error const &error)
    {
      EXPECT_EQ (error.code (), protocol_errc::nak);
    }
}

TEST (LumexProtocolClientNames,
      Client_ADeadlineEndsAWaitWithADefaultNakWhateverALateHandlerDoes)
{
  thread_t bench;
  using nak_type = std::uint32_t;
  using wait_type = pr::detail::call_wait_t<int, nak_type>;
  using handler_type = pr::detail::call_wait_handler_t<int, nak_type, true>;
  std::shared_ptr<wait_type> const wait = std::make_shared<wait_type> ();
  tr::deadline_t const deadline (5);
  // The handler of the call comes after the deadline, on another thread,
  // while the caller has returned. It holds its copy of the wait from the
  // start: nothing it does before it writes is ordered after the caller (a
  // copy of the wait made then would be), so under a thread sanitizer a read
  // of the NAK outside the lock shows up here.
  handler_type handler = { wait };
  std::thread late (
      [handler] () mutable
        {
          std::this_thread::sleep_for (std::chrono::milliseconds (60));
          handler (make_error_code (protocol_errc::nak), 4, nak_type (9));
        });
  pr::detail::call_end_t<nak_type> const ended
      = pr::detail::wait_for_call (bench.client->engine (), wait, &deadline);
  EXPECT_EQ (ended.error, protocol_errc::timeout);
  EXPECT_EQ (ended.nak, 0u);
  late.join ();
  EXPECT_TRUE (wait->done);
}

TEST (LumexProtocolClientNames,
      Client_AHandlerThatIsInTimeGivesTheNakOfTheWaitToTheCaller)
{
  thread_t bench;
  using nak_type = std::uint32_t;
  using wait_type = pr::detail::call_wait_t<int, nak_type>;
  using handler_type = pr::detail::call_wait_handler_t<int, nak_type, true>;
  std::shared_ptr<wait_type> const wait = std::make_shared<wait_type> ();
  handler_type handler = { wait };
  handler (make_error_code (protocol_errc::nak), 4, nak_type (9));
  tr::deadline_t const deadline (400);
  pr::detail::call_end_t<nak_type> const ended
      = pr::detail::wait_for_call (bench.client->engine (), wait, &deadline);
  EXPECT_EQ (ended.error, protocol_errc::nak);
  EXPECT_EQ (ended.nak, 9u);
}

TEST (LumexProtocolClientNames, Client_ARowThatIsNoAckNakTakesNoThirdArgument)
{
  using plain_two = two_t;
  // The shape of the handler of three arguments is not taken by a row of
  // another kind: the trait says so (a compile check holds the error).
  EXPECT_FALSE ((pr::detail::takes_nak_t<three_t, lamp_t::STATUS_t>::value));
  EXPECT_TRUE ((pr::detail::takes_nak_t<three_t, lamp_t::START_t>::value));
  EXPECT_FALSE ((pr::detail::takes_nak_t<plain_two, lamp_t::START_t>::value));
  EXPECT_FALSE ((pr::detail::takes_nak_t<generic_t, lamp_t::START_t>::value));
}

TEST (LumexProtocolClientNames,
      Client_AMovedFromClientAnswersAnAckNakCallWithACancelledErrorAndNoNak)
{
  pr::client<lamp_t> empty;
  pr::call_result_t<lamp_t::START_t> const sync
      = empty.START (std::uint8_t (1));
  ASSERT_FALSE (sync.has_value ());
  EXPECT_EQ (sync.error (), tr::error::transport_errc::cancelled);
  EXPECT_EQ (sync.error ().nak ().reason (), static_cast<refusal_reason> (0));
  std::promise<std::error_code> done;
  empty.START (std::uint8_t (1),
               [&done] (std::error_code error, pr::reply_of<lamp_t::START_t>,
                        pr::nak_of<lamp_t::START_t> nak)
                 {
                   EXPECT_EQ (nak.detail (), 0);
                   done.set_value (error);
                 });
  EXPECT_EQ (done.get_future ().get (), tr::error::transport_errc::cancelled);
}

TEST (LumexProtocolClientNames,
      Client_ARefusedCallOfAnAckNakRowGivesADefaultNakToAThreeArgumentHandler)
{
  bench_t bench;
  // Two arguments for a row of one field: the call is refused before
  // anything is sent (the value does not fit), and the handler is not called
  // inside the call.
  std::shared_ptr<nak_outcome_t> const out
      = std::make_shared<nak_outcome_t> ();
  bench.client->START (300, three_t{ out });
  EXPECT_EQ (out->calls, 0);
  ASSERT_TRUE (bench.run_until ([&] () { return out->calls != 0; }));
  EXPECT_EQ (out->error, protocol_errc::invalid_value);
  EXPECT_EQ (out->nak.detail (), 0);
  EXPECT_EQ (bench.device->statistics ().requests, 0u);
}
