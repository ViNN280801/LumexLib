#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>

#include "common/measure.hpp"
#include "lumex/core/smart_ptr/LumexSmartPtr"

namespace
{
namespace sp = lumex::core::smart_ptr;

template <typename Weak>
std::uint64_t
observe (Weak const &weak)
{
  auto const owner = weak.lock ();
  return owner ? static_cast<std::uint64_t> (*owner) : 0U;
}

template <typename Weak, typename Shared>
void
check_live (Weak const &weak, Shared const &original)
{
  {
    auto const owner = weak.lock ();
    if (weak.expired () || !owner || owner.get () != original.get ()
        || *owner != 42 || owner.use_count () != 2 || weak.use_count () != 2
        || owner.owner_before (original) || original.owner_before (owner))
      throw std::runtime_error ("Live weak pointer promotion failed");
  }
  if (observe (weak) != 42 || weak.use_count () != 1)
    throw std::runtime_error ("Temporary owner was not released");
}

template <typename Weak>
void
check_expired (Weak const &weak)
{
  auto const owner = weak.lock ();
  if (!weak.expired () || weak.use_count () != 0 || owner
      || owner.use_count () != 0 || observe (weak) != 0)
    throw std::runtime_error ("Expired weak pointer acquired an owner");
}

void
run (char const *name, sp::weak_ptr<int> const &weak,
     std::weak_ptr<int> const &reference)
{
  auto const promote = [&weak] (std::size_t) { return observe (weak); };
  auto const standard
      = [&reference] (std::size_t) { return observe (reference); };
  bench::compare (name, 0, 1048576U, "Lumex", sizeof (weak), promote, "std",
                  sizeof (reference), standard);
}
} // namespace

int
main ()
{
  auto owner = sp::make_shared<int> (42);
  auto standard = std::make_shared<int> (42);
  sp::weak_ptr<int> const weak = owner;
  std::weak_ptr<int> const reference = standard;
  check_live (weak, owner);
  check_live (reference, standard);
  run ("lock-live", weak, reference);

  owner.reset ();
  standard.reset ();
  check_expired (weak);
  check_expired (reference);
  run ("lock-expired", weak, reference);
}
