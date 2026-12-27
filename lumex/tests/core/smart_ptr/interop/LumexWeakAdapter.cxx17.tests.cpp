// C++17 gives both families the same stored pointer type for arrays.
#include <memory>

#include <gtest/gtest.h>

#include "lumex/core/smart_ptr/LumexSmartPtr"

namespace
{
namespace sp = lumex::core::smart_ptr;

TEST (LumexWeakAdapterTest, ArrayImportRetainsTheOriginalAllocation)
{
  std::shared_ptr<int[]> source (new int[2]{ 1, 2 });
  std::weak_ptr<int[]> const weak (source);
  auto owner = sp::weak_from_std (weak).lock ();
  ASSERT_EQ (owner.get (), source.get ());
  source.reset ();
  EXPECT_EQ (owner[1], 2);
  owner.reset ();
  EXPECT_TRUE (weak.expired ());
}

TEST (LumexWeakAdapterTest, ArrayExportRetainsTheOriginalAllocation)
{
  sp::shared_ptr<int[]> source (new int[2]{ 3, 4 });
  sp::weak_ptr<int[]> const weak (source);
  auto owner = sp::weak_to_std (weak).lock ();
  ASSERT_EQ (owner.get (), source.get ());
  source.reset ();
  EXPECT_EQ (owner[1], 4);
  owner.reset ();
  EXPECT_TRUE (weak.expired ());
}
} // namespace
