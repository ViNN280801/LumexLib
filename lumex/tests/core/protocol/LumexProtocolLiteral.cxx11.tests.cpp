#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/core/protocol/LumexProtocol"

namespace
{
namespace protocol = lumex::core::protocol;
namespace dsl = protocol::dsl;
namespace field = protocol::field;

LUMEX_PROTOCOL_LAYOUT (pair_t, (u8_, u8_), (first, second));
using record = field::record<field::u8_<>, field::u8_<>>;
using named = pair_t::lumex_value<record>;
constexpr named default_fields;
constexpr record raw_fields{};
constexpr named converted_fields (raw_fields);
constexpr field::alternatives<int, double> choice;
constexpr field::text_view empty;
constexpr field::text_view null_text (nullptr);
constexpr field::text_view terminated ("abc\0def");
static_assert (null_text.data () == nullptr && null_text.empty (),
               "null text");
static_assert (terminated.size () == 3 && terminated.data ()[2] == 'c',
               "null terminator");
constexpr field::text_view view ("abc", 2);
constexpr protocol::index::describe_options_t description;
constexpr protocol::layout::detail::key_text text (dsl::make_key ("GO"));
constexpr protocol::layout::detail::key_text letter ('S');
constexpr protocol::registry::limits_t limits (-1, 1);
constexpr dsl::timeout_t timeout (42);
constexpr dsl::retries_t retries (-1);
constexpr dsl::stream_t interval (3);
constexpr dsl::log_level_t trace (dsl::level::trace);
constexpr dsl::firmware_t firmware (2, 5);
constexpr dsl::option_set<dsl::timeout_t, dsl::retries_t> options (timeout,
                                                                   retries);

static_assert (choice.index () == 0 && choice.get<0> () == 0,
               "first alternative");
static_assert (empty.size () == 0 && view.size () == 2, "text views");
static_assert (text.size == 2 && text.data[1] == 'O', "text key");
static_assert (letter.size == 1 && letter.data[0] == 'S', "character key");
static_assert (!description.show_raw && description.dump_limit == 256
                   && description.text_limit == 256,
               "default limits");
static_assert (timeout.milliseconds == 42 && !retries.fits
                   && interval.interval_ms == 3,
               "numeric options");
static_assert (trace.value == dsl::level::trace && firmware.to == 5,
               "row options");
static_assert (limits.lower == -1 && limits.upper == 1, "registry limits");
static_assert (std::is_trivially_destructible<named>::value, "named values");
static_assert (std::is_trivially_destructible<decltype (choice)>::value,
               "alternatives");
static_assert (std::is_trivially_destructible<decltype (options)>::value,
               "option set");
static_assert (std::is_trivially_destructible<decltype (text)>::value,
               "key text");
static_assert (std::is_trivially_destructible<decltype (description)>::value,
               "description options");
}

TEST (LumexProtocolLiteralTest, NamedFieldsStartAtZero)
{
  EXPECT_EQ (default_fields.first (), 0);
  EXPECT_EQ (converted_fields.second (), 0);
}
