/*
MIT License

Copyright (c) 2026 Alexandre GARCIN

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

#pragma once

#include <memory>

namespace promise {

/**
 * @brief Lightweight enable_shared_from_this replacement whose self reference can be bound
 * explicitly.
 *
 * Standard `std::enable_shared_from_this` cannot be bound to aliasing `std::shared_ptr`s, which
 * share an existing control block without allocating a new one. This helper stores a weak
 * reference that the factories set explicitly, allowing resolve/reject handles to be aliases of
 * the resolver's control block with the same `shared_from_this()` contract.
 *
 * @tparam Derived Concrete handle type.
 */
template <class DERIVED>
class EnableSharedFromThis {
public:
   /** @brief Return a shared pointer to this object; throws if no ownership was bound. */
   [[nodiscard]] std::shared_ptr<DERIVED> shared_from_this() {
      auto self = weak_this_.lock();
      if (!self) {
         throw std::bad_weak_ptr{};
      }

      return self;
   }

   /** @brief Return a const shared pointer to this object; throws if no ownership was bound. */
   [[nodiscard]] std::shared_ptr<DERIVED const> shared_from_this() const {
      auto self = weak_this_.lock();
      if (!self) {
         throw std::bad_weak_ptr{};
      }

      return self;
   }

   /** @brief Return a weak pointer to this object. */
   [[nodiscard]] std::weak_ptr<DERIVED> weak_from_this() noexcept { return weak_this_; }

   /** @brief Return a const weak pointer to this object. */
   [[nodiscard]] std::weak_ptr<DERIVED const> weak_from_this() const noexcept { return weak_this_; }

   /**
    * @brief Bind the self reference used by shared_from_this().
    *
    * @param self Shared pointer owning this object.
    */
   void BindSharedFromThis(std::shared_ptr<DERIVED> const& self) const noexcept {
      weak_this_ = self;
   }

protected:
   /** @brief Construct with an unbound self reference. */
   EnableSharedFromThis() noexcept = default;

   /**
    * @brief Construct with an unbound self reference.
    *
    * The bound weak reference is deliberately not copied so a derived handle copy does not
    * alias the original's ownership tracking.
    */
   EnableSharedFromThis(EnableSharedFromThis const&) noexcept {}

   /**
    * @brief Assign without altering the bound self reference.
    *
    * @return Reference to this object.
    */
   EnableSharedFromThis& operator=(EnableSharedFromThis const&) noexcept { return *this; }

   /** @brief Destroy the helper. */
   ~EnableSharedFromThis() = default;

private:
   /** @brief Weak reference bound by BindSharedFromThis(). */
   mutable std::weak_ptr<DERIVED> weak_this_{};
};

}  // namespace promise
