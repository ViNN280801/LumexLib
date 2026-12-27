#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/core/smart_ptr/ctl/LumexSmartPtrCounter.hpp"
#include "lumex/core/smart_ptr/detail/LumexSmartPtrTraits.hpp"

namespace
{
namespace detail = lumex::core::smart_ptr::detail;
using allocator = detail::block_allocator<char>;
constexpr detail::block_allocator<int> source;
constexpr allocator rebound (source);
constexpr detail::ebo_member<allocator, 0> empty_copy (rebound);
constexpr detail::ebo_member<allocator, 1> empty_move (allocator{});
constexpr int payload = 5;
constexpr detail::ebo_member<int, 0> copy (payload);
constexpr detail::ebo_member<int, 1> moved (6);
constexpr detail::split_counter counter (7);
static_assert (std::is_trivially_destructible<allocator>::value, "allocator");
static_assert (std::is_trivially_destructible<decltype (empty_move)>::value,
               "empty base");
static_assert (std::is_trivially_destructible<decltype (copy)>::value,
               "stored value");
static_assert (std::is_trivially_destructible<decltype (counter)>::value,
               "split counter");
}

TEST (LumexSmartPtrLiteralTest, CounterAndStoredValuesKeepTheirInitialValues)
{
  auto first = copy;
  auto second = moved;
  EXPECT_EQ (first.get (), 5);
  EXPECT_EQ (second.get (), 6);
  EXPECT_EQ (counter.use_count (), 7);
}
