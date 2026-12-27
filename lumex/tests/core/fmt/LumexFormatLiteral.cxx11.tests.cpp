// Format strings with a known length do not need the C++14 length scan.
#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/core/fmt/LumexFormat.hpp"
#include "lumex/core/reflection/reflected_enum/LumexReflectedEnum.hpp"

namespace fmt = lumex::core::fmt;
namespace detail = fmt::Detail;

LUMEX_DEFINE_REFLECTED_ENUM (literal_color, unsigned char, (red), (green))

namespace
{
constexpr detail::basic_string_ref<char> empty;
constexpr detail::basic_string_ref<char> text ("{}", 2);
constexpr fmt::FormatString<int> checked (text);
constexpr fmt::runtime_format_string_t<char> unchecked{ text };
constexpr fmt::FormatString<int> runtime_text (unchecked);
constexpr fmt::FormatParseContext parse (text, 1);
constexpr detail::arg_ref_t<char> reference;
constexpr detail::format_specs_t<char> specs;
constexpr detail::format_arg_t<char> argument;
constexpr fmt::FormatArgs no_args;

detail::counting_buffer<char> sink;
constexpr fmt::basic_appender<char> output (sink);
constexpr fmt::FormatContext context (sink, no_args, nullptr);
constexpr detail::format_handler<char> handler (sink, text, no_args, nullptr);
constexpr detail::builtin_formatter<char> builtin (detail::SpecKind::string);
constexpr fmt::formatter<int> integer;
constexpr fmt::formatter<literal_color> color;
constexpr fmt::ostream_formatter<char> stream;

static_assert (empty.size () == 0 && checked.get ().size () == 2, "views");
static_assert (parse.end () - parse.begin () == 2, "parse range");
static_assert (reference.kind == detail::ArgRefKind::none, "no reference");
static_assert (specs.width == 0 && specs.precision == -1, "default specs");
static_assert (argument.kind == detail::ArgKind::none
                   && argument.unsigned_value == 0,
               "active member");
static_assert (no_args.size () == 0, "argument counts");
static_assert (std::is_trivially_destructible<decltype (checked)>::value,
               "format string");
static_assert (std::is_trivially_destructible<decltype (parse)>::value,
               "parse context");
static_assert (std::is_trivially_destructible<decltype (handler)>::value,
               "format handler");
static_assert (std::is_trivially_destructible<decltype (output)>::value,
               "appender");
static_assert (std::is_trivially_destructible<decltype (builtin)>::value,
               "builtin formatter");
static_assert (std::is_trivially_destructible<decltype (integer)>::value,
               "int formatter");
static_assert (std::is_trivially_destructible<decltype (color)>::value,
               "enum formatter");
static_assert (std::is_trivially_destructible<decltype (stream)>::value,
               "stream formatter");
}

TEST (LumexFormatLiteralTest, ViewsRetainTheirOriginalTargets)
{
  EXPECT_EQ (runtime_text.get ().data (), text.data ());
  EXPECT_EQ (&output.buffer (), &sink);
  EXPECT_EQ (context.args ().size (), 0);
  EXPECT_EQ (handler.field_start (), fmt::format_error::no_position ());
  EXPECT_EQ (fmt::format (checked, 42), "42");
}
