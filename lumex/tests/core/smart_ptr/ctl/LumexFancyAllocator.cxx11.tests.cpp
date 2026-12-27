// A raw address alone cannot return this allocation to its allocator.
#include <cstddef>
#include <memory>
#include <new>

#include <gtest/gtest.h>

#include "lumex/core/smart_ptr/LumexSmartPtr"

namespace
{
namespace sp = lumex::core::smart_ptr;

struct ledger_t
{
  unsigned allocations = 0;
  unsigned releases = 0;
  unsigned token = 0;
  bool fail = false;
};

template <class T> class tagged_pointer
{
public:
  tagged_pointer () noexcept : address (nullptr), token (0) {}
  tagged_pointer (T *p, unsigned tag) noexcept : address (p), token (tag) {}

  T *
  operator->() const noexcept
  {
    return address;
  }

  T *address;
  unsigned token;
};

template <class T> class tagged_allocator
{
public:
  using value_type = T;
  using pointer = tagged_pointer<T>;

  explicit tagged_allocator (ledger_t &ledger) noexcept : state (&ledger) {}

  template <class U>
  tagged_allocator (tagged_allocator<U> const &other) noexcept
      : state (other.state)
  {
  }

  pointer
  allocate (std::size_t n)
  {
    if (state->fail)
      throw std::bad_alloc ();
    T *const memory = std::allocator<T> ().allocate (n);
    ++state->allocations;
    return pointer (memory, ++state->token);
  }

  void
  deallocate (pointer memory, std::size_t n) noexcept
  {
    EXPECT_EQ (memory.token, state->token);
    EXPECT_EQ (n, 1u);
    ++state->releases;
    std::allocator<T> ().deallocate (memory.address, n);
  }

  ledger_t *state;
};

TEST (LumexFancyAllocatorTest, WeakOwnerDefersDeallocationOfInplaceBlock)
{
  ledger_t ledger;
  auto owner = sp::allocate_shared<int> (tagged_allocator<int> (ledger), 7);
  sp::weak_ptr<int> weak (owner);
  EXPECT_EQ (*owner, 7);
  EXPECT_EQ (ledger.allocations, 1u);
  owner.reset ();
  EXPECT_TRUE (weak.expired ());
  EXPECT_EQ (ledger.releases, 0u);
  weak.reset ();
  EXPECT_EQ (ledger.releases, 1u);
}

TEST (LumexFancyAllocatorTest, SeparateObjectAndControlBlockEndIndependently)
{
  ledger_t ledger;
  int calls = 0;
  auto deleter = [&calls] (int *value)
    {
      ++calls;
      delete value;
    };
  sp::shared_ptr<int> owner (new int (1), deleter,
                             tagged_allocator<int> (ledger));
  EXPECT_NE (sp::get_deleter<decltype (deleter)> (owner), nullptr);
  sp::weak_ptr<int> weak (owner);
  owner.reset ();
  EXPECT_EQ (calls, 1);
  EXPECT_EQ (ledger.releases, 0u);
  weak.reset ();
  EXPECT_EQ (ledger.releases, 1u);
  EXPECT_EQ (calls, 1);

  ledger.fail = true;
  EXPECT_THROW (sp::shared_ptr<int> (new int (2), deleter,
                                     tagged_allocator<int> (ledger)),
                std::bad_alloc);
  EXPECT_EQ (calls, 2);
  EXPECT_EQ (ledger.allocations, 1u);
  EXPECT_EQ (ledger.releases, 1u);
}

TEST (LumexFancyAllocatorTest, FailedConstructionReturnsTheOriginalPointer)
{
  class fails
  {
  public:
    fails () { throw 42; }
  };
  ledger_t ledger;
  EXPECT_THROW (sp::allocate_shared<fails> (tagged_allocator<int> (ledger)),
                int);
  EXPECT_EQ (ledger.allocations, 1u);
  EXPECT_EQ (ledger.releases, 1u);
}
} // namespace
