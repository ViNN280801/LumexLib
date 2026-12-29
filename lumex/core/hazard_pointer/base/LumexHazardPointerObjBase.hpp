/*
 * Copyright (c) 2026 Vladislav Semykin <vladislav.semykin@gmail.com>
 *
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of
 * charge, to any person obtaining a copy
 * of this software and associated
 * documentation files (the "Software"), to deal
 * in the Software without
 * restriction, including without limitation the rights
 * to use, copy,
 * modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the
 * Software, and to permit persons to whom the Software is
 * furnished to do
 * so, subject to the following conditions:
 *
 * The above copyright notice
 * and this permission notice shall be included in
 * all copies or substantial
 * portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT
 * WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO
 * THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE
 * LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH
 * THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/**
 * @file LumexHazardPointerObjBase.hpp
 * @brief `hazard_pointer_obj_base<T, D>`, the base class of objects that
 * hazard pointers protect, and the trait `is_hazard_protectable`.
 * @details A class `T` is hazard-protectable ([saferecl.hp.general]) when it
 * has exactly one base class of the form `hazard_pointer_obj_base<T, D>` for
 * some `D`, that base is public and not virtual, and no base class is a
 * `hazard_pointer_obj_base` of another object type. `retire` hands the object
 * to the domain; its deleter runs, on some thread, once no hazard pointer
 * protects the object ([saferecl.hp.base]). `retire` may reclaim other
 * possibly-reclaimable objects on the calling thread.
 *
 * The base carries a two-word retire node and the deleter (stored through the
 * empty base optimization when `D` is an empty, non-final class). A copy or a
 * move of an object makes a fresh node: the copy is not retired, even when the
 * source is; assignment leaves the node of the target alone. An object is
 * retired at most once (retiring it twice aborts through `LUMEX_ASSERT`); the
 * deleter must not throw.
 *
 * The classes are the library's own on every standard and toolchain, in
 * `lumex::core::hazard_pointer`; the API shape is the standard's.
 */
#ifndef LUMEX_CORE_HAZARD_POINTER_BASE_HAZARD_POINTER_OBJ_BASE_HPP
#define LUMEX_CORE_HAZARD_POINTER_BASE_HAZARD_POINTER_OBJ_BASE_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <type_traits>
#include <utility>

#include "lumex/core/hazard_pointer/engine/LumexHazardPointerEngine.hpp"
#include "lumex/core/utility/assert/LumexAssert.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"

namespace lumex
{
namespace core
{
namespace hazard_pointer
{
template <class T, class D = std::default_delete<T>>
class hazard_pointer_obj_base;

class hazard_pointer;

namespace detail
{
// The record a retired object carries, as a member (not a base class) so the
// names of node_t do not leak into the protected class. Copying or moving an
// object makes a fresh, not retired node; assigning one object to another
// changes nothing. The class is standard-layout with the node as its only
// member, so the two pointers convert by reinterpret_cast.
class node_base
{
protected:
  node_base () LUMEX_NOEXCEPT
  {
    engine::init_node (lumex_hazard_pointer_retire_node_);
  }
  node_base (node_base const &) LUMEX_NOEXCEPT
  {
    engine::init_node (lumex_hazard_pointer_retire_node_);
  }
  node_base (node_base &&) LUMEX_NOEXCEPT
  {
    engine::init_node (lumex_hazard_pointer_retire_node_);
  }
  node_base &
  operator= (node_base const &) LUMEX_NOEXCEPT
  {
    return *this;
  }
  node_base &
  operator= (node_base &&) LUMEX_NOEXCEPT
  {
    return *this;
  }
  ~node_base () = default;

  engine::node_t *
  node () LUMEX_NOEXCEPT
  {
    return &lumex_hazard_pointer_retire_node_;
  }

  engine::node_t const *
  node () const LUMEX_NOEXCEPT
  {
    return &lumex_hazard_pointer_retire_node_;
  }

  static node_base *
  from_node (engine::node_t *node) LUMEX_NOEXCEPT
  {
    return reinterpret_cast<node_base *> (node);
  }

private:
  template <class, class>
  friend class ::lumex::core::hazard_pointer::hazard_pointer_obj_base;

  engine::node_t lumex_hazard_pointer_retire_node_;
};

static_assert (std::is_standard_layout<node_base>::value,
               "The retire node must share the address of its base");

#if defined(_MSC_VER) && defined(__clang__)
// Only the compile-time size query in node_key names this array. A local
// static array would consume sizeof (T) bytes in unoptimized builds.
template <class T> struct node_layout_t
{
  alignas (T) static unsigned char storage[sizeof (T)];
};

template <class T>
alignas (T) unsigned char node_layout_t<T>::storage[sizeof (T)];
#endif

template <class D> struct is_final_class
{
#if defined(__GNUC__) || defined(__clang__) || defined(_MSC_VER)
  static bool const value = __is_final (D);
#else
  static bool const value = false;
#endif
};

template <class D> bool const is_final_class<D>::value;

// Holds the deleter; an empty deleter takes no space.
template <class D, bool = std::is_empty<D>::value && !is_final_class<D>::value>
class deleter_storage
{
protected:
  deleter_storage () = default;
  deleter_storage (deleter_storage const &) = default;
  deleter_storage (deleter_storage &&) = default;
  deleter_storage &operator= (deleter_storage const &) = default;
  deleter_storage &operator= (deleter_storage &&) = default;
  ~deleter_storage () = default;

  D &
  get_deleter () LUMEX_NOEXCEPT
  {
    return deleter_;
  }

private:
  D deleter_;
};

template <class D> class deleter_storage<D, true> : private D
{
protected:
  deleter_storage () = default;
  deleter_storage (deleter_storage const &) = default;
  deleter_storage (deleter_storage &&) = default;
  deleter_storage &operator= (deleter_storage const &) = default;
  deleter_storage &operator= (deleter_storage &&) = default;
  ~deleter_storage () = default;

  D &
  get_deleter () LUMEX_NOEXCEPT
  {
    return *this;
  }
};

template <class...> struct make_void
{
  using type = void;
};

template <class U, class D> struct base_pair
{
  using object_type = U;
  using deleter_type = D;
};

// Declared, never defined. The first overload deduces the object and deleter
// type of the only base of the form hazard_pointer_obj_base<U, D> (a second
// one or none make the deduction fail) and takes part only when T is that U,
// the base is accessible (is_convertible honors access, which a call in
// decltype does not on every compiler: a private or protected base must make
// the overload vanish, not the program ill-formed) and the conversion back
// from the base exists (a virtual base has none).
template <class T, class U, class D,
          class = decltype (static_cast<U *> (
              std::declval<hazard_pointer_obj_base<U, D> *> ()))>
typename std::enable_if<
    std::is_same<U, typename std::remove_cv<T>::type>::value
        && std::is_convertible<
            T *, hazard_pointer_obj_base<U, D> const volatile *>::value,
    std::true_type>::type
protectable_probe (hazard_pointer_obj_base<U, D> const volatile *);

template <class T> std::false_type protectable_probe (...);

// The object and deleter type of the base of a protectable T.
template <class U, class D>
base_pair<U, D> base_of_probe (hazard_pointer_obj_base<U, D> const volatile *);

// Qualify both probes. A function associated with T must not participate
// in the overload set used to discover its hazard pointer base.
template <class T>
using probe_result_t
    = decltype (detail::protectable_probe<T> (std::declval<T *> ()));

template <class T, bool = probe_result_t<T>::value> struct protectable_base
{
  using type = void;
};

template <class T> struct protectable_base<T, true>
{
  using pair_type = decltype (detail::base_of_probe (std::declval<T *> ()));
  using type = hazard_pointer_obj_base<typename pair_type::object_type,
                                       typename pair_type::deleter_type>;
};

template <class T>
struct protectable_impl
    : std::integral_constant<bool, probe_result_t<T>::value>
{
  using base_type = typename protectable_base<T>::type;
};
} // namespace detail

/**
 * @brief True when `T` is hazard-protectable ([saferecl.hp.general]).
 * @details `T` may be cv-qualified. `T` must be complete.
 */
template <class T>
struct is_hazard_protectable
    : std::integral_constant<bool, detail::protectable_impl<T>::value>
{
};

/**
 * @brief Base class of objects that hazard pointers protect
 * ([saferecl.hp.base]).
 * @tparam T The most derived class, the one that derives from this base.
 * @tparam D The function object that reclaims an object: default
 * constructible and move assignable.
 */
template <class T, class D>
class hazard_pointer_obj_base : private detail::node_base,
                                private detail::deleter_storage<D>
{
public:
  /**
   * @brief Retires the object: it is reclaimed with `d` once no hazard
   * pointer protects it.
   * @param[in] d The deleter, move-assigned to the stored one.
   * @pre `T` is hazard-protectable. The object was not retired before, and
   * moving `d` does not throw.
   * @note May reclaim other possibly-reclaimable objects on this thread.
   */
  void
  retire (D d = D ()) LUMEX_NOEXCEPT
  {
    static_assert (is_hazard_protectable<T>::value,
                   "T must have exactly one public, non-virtual base "
                   "hazard_pointer_obj_base<T, D>");
    // An empty deleter is a base too and can declare its own node ().
    engine::node_t *const record = detail::node_base::node ();
    LUMEX_ASSERT (node_key (static_cast<T *> (this)) == record);
    this->get_deleter () = std::move (d);
    record->reclaim = &hazard_pointer_obj_base::reclaim_node;
    engine::retire_node (record);
  }

  /**
   * @brief Extension: reclaims the object now when no hazard pointer
   * protects it, otherwise retires it.
   * @param[in] d The deleter, move-assigned to the stored one.
   * @return True when the deleter ran before the call returned; false when
   * a hazard pointer named the object and it was retired (reclaimed once
   * nobody protects it).
   * @pre As `retire`. Remove the object from its shared source first.
   * @note A hazard pointer held by this thread also causes retirement.
   * @note The scan checks pool membership masks and reads the slots that
   * can be in use, including cached slots. It needs no allocation and
   * does not traverse other retired objects. Immediate reclamation calls
   * the deleter on this thread without a lock. A retired object may be
   * reclaimed on another thread. Not in the standard's interface.
   */
  bool
  reclaim_or_retire (D d = D ()) LUMEX_NOEXCEPT
  {
    static_assert (is_hazard_protectable<T>::value,
                   "T must have exactly one public, non-virtual base "
                   "hazard_pointer_obj_base<T, D>");
    engine::node_t *const record = detail::node_base::node ();
    LUMEX_ASSERT (node_key (static_cast<T *> (this)) == record);
    this->get_deleter () = std::move (d);
    record->reclaim = &hazard_pointer_obj_base::reclaim_node;
    return engine::reclaim_or_retire (record);
  }

protected:
  hazard_pointer_obj_base () = default;
  hazard_pointer_obj_base (hazard_pointer_obj_base const &) = default;
  hazard_pointer_obj_base (hazard_pointer_obj_base &&) = default;
  hazard_pointer_obj_base &operator= (hazard_pointer_obj_base const &)
      = default;
  hazard_pointer_obj_base &operator= (hazard_pointer_obj_base &&) = default;
  ~hazard_pointer_obj_base () = default;

private:
  friend class hazard_pointer;

  // The candidate may already have been destroyed. Even a non-virtual
  // upcast would require a live object. Compute the offset from the type
  // alone and use the result only as a key for the domain's address scan.
  static void const *
  node_key (void const volatile *candidate) LUMEX_NOEXCEPT
  {
    static_assert (sizeof (std::uintptr_t) == sizeof (void *),
                   "Hazard slots require flat pointer-sized addresses");
#if defined(_MSC_VER)
    // A Microsoft member pointer can encode an offset relative to another
    // base that supplies the virtual-base pointer. Ask the compiler for the
    // offset from the complete object, without looking up a name in T.
#if defined(__clang__)
    // Clang rejects qualified member names in offsetof. Mode zero measures
    // the bytes from the base to the end of the complete storage. The
    // builtin never evaluates the casts or constructs a T.
    using layout_type = detail::node_layout_t<T>;
    LUMEX_CONSTEXPR std::size_t remaining = __builtin_object_size (
        static_cast<detail::node_base *> (
            static_cast<hazard_pointer_obj_base *> (static_cast<T *> (
                static_cast<void *> (&layout_type::storage)))),
        0);
    static_assert (remaining <= sizeof (T),
                   "The compiler must determine the retire node offset");
    LUMEX_CONSTEXPR std::size_t offset = sizeof (T) - remaining;
#else
    LUMEX_CONSTEXPR std::size_t offset = __builtin_offsetof (
        T, ::lumex::core::hazard_pointer::detail::node_base::
               lumex_hazard_pointer_retire_node_);
#endif
    static_assert (offset <= sizeof (T) - sizeof (engine::node_t),
                   "The retire node must fit in the protected object");
#elif defined(__GXX_ABI_VERSION)
    // Itanium C++ ABI 2.3.1 represents a data member pointer by its
    // ptrdiff_t byte offset. Convert through the private base first so
    // that the compiler applies both non-virtual adjustments.
    engine::node_t hazard_pointer_obj_base::*const member
        = &detail::node_base::lumex_hazard_pointer_retire_node_;
    engine::node_t T::*const adjusted = member;
    std::ptrdiff_t offset;
    static_assert (sizeof (adjusted) == sizeof (offset),
                   "Unexpected data member pointer representation");
    std::memcpy (&offset, &adjusted, sizeof (offset));
#else
    static_assert (sizeof (T) == 0, "Unsupported hazard pointer layout");
    std::size_t const offset = 0;
#endif
    return reinterpret_cast<void const *> (
        reinterpret_cast<std::uintptr_t> (candidate)
        + static_cast<std::uintptr_t> (offset));
  }

  static void
  reclaim_node (engine::node_t *node) LUMEX_NOEXCEPT
  {
    hazard_pointer_obj_base *self = static_cast<hazard_pointer_obj_base *> (
        detail::node_base::from_node (node));
    T *object = static_cast<T *> (self);
    self->get_deleter () (object);
  }
};
} // namespace hazard_pointer
} // namespace core
} // namespace lumex

#endif // !LUMEX_CORE_HAZARD_POINTER_BASE_HAZARD_POINTER_OBJ_BASE_HPP
