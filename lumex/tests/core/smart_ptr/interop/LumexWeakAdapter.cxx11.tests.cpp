// A weak adapter observes a source control block across the two families.
#include <memory>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#include "lumex/core/smart_ptr/LumexSmartPtr"

namespace
{
namespace sp = lumex::core::smart_ptr;

template <class T>
auto can_import (int)
    -> decltype (sp::weak_from_std (std::declval<std::weak_ptr<T> const &> ()),
                 std::true_type ());

template <class T> std::false_type can_import (...);

template <class T>
auto can_export (int)
    -> decltype (sp::weak_to_std (std::declval<sp::weak_ptr<T> const &> ()),
                 std::true_type ());

template <class T> std::false_type can_export (...);

TEST (LumexWeakAdapterTest, ArrayFactoriesRequireMatchingStoredPointers)
{
  using compatible = std::is_same<std::shared_ptr<int[]>::element_type, int>;
  static_assert (decltype (can_import<int[]> (0))::value == compatible::value,
                 "array import requires matching element types");
  static_assert (decltype (can_export<int[]> (0))::value == compatible::value,
                 "array export requires matching element types");
  SUCCEED ();
}

TEST (LumexWeakAdapterTest, EmptySourcesHaveNoOwners)
{
  auto const imported = sp::weak_from_std (std::weak_ptr<int> ());
  auto const exported = sp::weak_to_std (sp::weak_ptr<int> ());
  static_assert (
      std::is_same<decltype (imported.lock ()), sp::shared_ptr<int>>::value,
      "");
  static_assert (
      std::is_same<decltype (exported.lock ()), std::shared_ptr<int>>::value,
      "");
  static_assert (
      !std::is_convertible<decltype (imported), sp::weak_ptr<int>>::value, "");
  static_assert (
      !std::is_convertible<decltype (exported), std::weak_ptr<int>>::value,
      "");
  EXPECT_TRUE (imported.expired ());
  EXPECT_TRUE (exported.expired ());
  EXPECT_EQ (imported.lock ().use_count (), 0);
  EXPECT_EQ (exported.lock ().use_count (), 0);
}

TEST (LumexWeakAdapterTest, ImportObservesTheSourceAndPreservesAliases)
{
  auto owner = std::make_shared<std::pair<int, int>> (1, 2);
  int *const stored = &owner->second;
  std::weak_ptr<int> weak = std::shared_ptr<int> (owner, stored);
  auto const observer = sp::weak_from_std (weak);
  weak.reset ();
  EXPECT_EQ (observer.use_count (), 1);
  auto locked = observer.lock ();
  ASSERT_EQ (locked.get (), stored);
  EXPECT_EQ (observer.use_count (), 2);
  owner.reset ();
  EXPECT_FALSE (observer.expired ());
  EXPECT_EQ (*locked, 2);
  locked.reset ();
  EXPECT_TRUE (observer.expired ());
  EXPECT_EQ (observer.lock ().use_count (), 0);
}

TEST (LumexWeakAdapterTest, ExportObservesTheSourceAndPreservesAliases)
{
  auto owner = sp::make_shared<std::pair<int, int>> (1, 2);
  int *const stored = &owner->first;
  sp::weak_ptr<int> weak = sp::shared_ptr<int> (owner, stored);
  auto const observer = sp::weak_to_std (weak);
  weak.reset ();
  EXPECT_EQ (observer.use_count (), 1);
  auto locked = observer.lock ();
  ASSERT_EQ (locked.get (), stored);
  EXPECT_EQ (observer.use_count (), 2);
  owner.reset ();
  EXPECT_FALSE (observer.expired ());
  EXPECT_EQ (*locked, 1);
  locked.reset ();
  EXPECT_TRUE (observer.expired ());
  EXPECT_EQ (observer.lock ().use_count (), 0);
}

TEST (LumexWeakAdapterTest, IndependentExportsDoNotBindTheAliasedObject)
{
  class item : public std::enable_shared_from_this<item>
  {
  };
  struct container_t
  {
    item value;
  };
  auto owner = sp::make_shared<container_t> ();
  sp::weak_ptr<item> weak = sp::shared_ptr<item> (owner, &owner->value);
  auto const observer = sp::weak_to_std (weak);
  auto first = observer.lock ();
  auto second = observer.lock ();
  ASSERT_EQ (first.get (), &owner->value);
  ASSERT_EQ (second.get (), first.get ());
  EXPECT_TRUE (first.owner_before (second) || second.owner_before (first));
  EXPECT_THROW (first->shared_from_this (), std::bad_weak_ptr);
}

TEST (LumexWeakAdapterTest, LiveNullAliasesKeepTheirOwner)
{
  auto standard = std::make_shared<int> (1);
  std::weak_ptr<int> from = std::shared_ptr<int> (standard, nullptr);
  auto imported = sp::weak_from_std (from).lock ();
  EXPECT_EQ (imported.get (), nullptr);
  EXPECT_EQ (imported.use_count (), 1);
  standard.reset ();
  EXPECT_FALSE (from.expired ());
  imported.reset ();
  EXPECT_TRUE (from.expired ());

  auto mine = sp::make_shared<int> (2);
  sp::weak_ptr<int> to = sp::shared_ptr<int> (mine, nullptr);
  auto exported = sp::weak_to_std (to).lock ();
  EXPECT_EQ (exported.get (), nullptr);
  EXPECT_EQ (exported.use_count (), 1);
  mine.reset ();
  EXPECT_FALSE (to.expired ());
  exported.reset ();
  EXPECT_TRUE (to.expired ());
}

TEST (LumexWeakAdapterTest, AliasesOfEmptyOwnersCannotBePromoted)
{
  int value = 1;
  std::weak_ptr<int> from
      = std::shared_ptr<int> (std::shared_ptr<int> (), &value);
  sp::weak_ptr<int> to = sp::shared_ptr<int> (sp::shared_ptr<int> (), &value);
  EXPECT_EQ (sp::weak_from_std (from).lock ().get (), nullptr);
  EXPECT_EQ (sp::weak_to_std (to).lock ().get (), nullptr);
}

TEST (LumexWeakAdapterTest, LocksUnwrapAndCannotResurrectExpiredWrappers)
{
  auto standard = std::make_shared<int> (1);
  auto mine = sp::from_std (standard);
  auto const observer = sp::weak_to_std (sp::weak_ptr<int> (mine));
  auto back = observer.lock ();
  ASSERT_EQ (back.get (), standard.get ());
  EXPECT_FALSE (back.owner_before (standard) || standard.owner_before (back));
  mine.reset ();
  EXPECT_TRUE (observer.expired ());
  EXPECT_EQ (observer.lock ().use_count (), 0);

  auto original = sp::make_shared<int> (2);
  auto wrapped = sp::to_std (original);
  auto const imported = sp::weak_from_std (std::weak_ptr<int> (wrapped));
  auto again = imported.lock ();
  ASSERT_EQ (again.get (), original.get ());
  EXPECT_FALSE (again.owner_before (original)
                || original.owner_before (again));
  wrapped.reset ();
  EXPECT_TRUE (imported.expired ());
  EXPECT_EQ (imported.lock ().use_count (), 0);
}
} // namespace
