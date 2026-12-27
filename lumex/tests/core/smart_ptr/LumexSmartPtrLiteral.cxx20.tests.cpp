#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#include "lumex/core/smart_ptr/LumexSmartPtr"

namespace ptr = lumex::core::smart_ptr;

TEST (LumexSmartPtrLiteralTest, EmptyOwnersNeedNoControlBlock)
{
#if __cplusplus >= 202002L
  constexpr ptr::shared_ptr<int> empty;
  constexpr ptr::shared_ptr<int> null (nullptr);
  constexpr ptr::weak_ptr<int> observer (empty);
  constexpr ptr::weak_ptr<int> none;
  constexpr ptr::detail::lumex_owner_deleter deleter (ptr::shared_ptr<void>{});
  static_assert (!deleter.owner (), "empty standard-library bridge");
  static_assert (!empty && !null && empty.use_count () == 0, "empty owners");
  static_assert (observer.expired () && none.use_count () == 0, "no owners");
  static_assert (!std::is_trivially_destructible<decltype (empty)>::value,
                 "owners must still release their control block");
  static_assert (!std::is_trivially_destructible<decltype (none)>::value,
                 "observers must still release their control block");
  EXPECT_FALSE (observer.lock ());
#else
  GTEST_SKIP () << "constexpr destruction unavailable";
#endif
}

TEST (LumexSmartPtrLiteralTest, AliasesOfEmptyOwnersCanBeCopiedAndMoved)
{
#if __cplusplus >= 202002L
  static_assert (
      []
        {
          int value = 7;
          ptr::shared_ptr<int> base;
          ptr::shared_ptr<int> alias (base, &value);
          ptr::shared_ptr<int> copy (alias);
          ptr::shared_ptr<int> moved (std::move (copy));
          ptr::shared_ptr<int const> converted (moved);
          ptr::shared_ptr<int const> result;
          result = alias;
          result = std::move (moved);
          copy = alias;
          copy = std::move (alias);
          ptr::weak_ptr<int> weak (copy);
          ptr::weak_ptr<int> other (weak);
          ptr::weak_ptr<int> third (std::move (other));
          ptr::weak_ptr<int const> view (weak);
          third = weak;
          other = std::move (third);
          view = other;
          view = std::move (weak);
          view = result;
          return converted.get () == &value && result.get () == &value
                 && !alias && !moved && copy.use_count () == 0
                 && view.expired ();
        }(),
      "pointer and ownership are independent");
  int value = 7;
  ptr::shared_ptr<int> alias (ptr::shared_ptr<int>{}, &value);
  EXPECT_EQ (alias.get (), &value);
  EXPECT_EQ (alias.use_count (), 0);
#else
  GTEST_SKIP () << "constexpr destruction unavailable";
#endif
}
