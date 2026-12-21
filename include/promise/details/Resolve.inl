/*
MIT License

Copyright (c) 2025 Alexandre GARCIN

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

#include "../core/Resolve.h"

#include <cassert>

namespace promise {

/**
 * @brief Construct a value resolver from an implementation callback.
 * @param resolver Shared resolver state.
 */
template <class T>
   requires(!std::is_void_v<T>)
Resolve<T>::Resolve(std::shared_ptr<Resolver<T>> resolver) noexcept
   : resolver_(std::move(resolver))
   , raw_resolver_(resolver_.get()) {}

/**
 * @brief Construct a value resolver owned by a resolver (non-owning back-reference).
 *
 * @param resolver Resolver shared state.
 */
template <class T>
   requires(!std::is_void_v<T>)
Resolve<T>::Resolve(Resolver<T>* resolver) noexcept
   : raw_resolver_(resolver) {}

/**
 * @brief Get the non-owning resolver back-reference.
 *
 * @return Pointer to the resolver state this handle forwards to.
 */
template <class T>
   requires(!std::is_void_v<T>)
Resolver<T>*
Resolve<T>::GetResolver() const noexcept {
   return raw_resolver_;
}

/**
 * @brief Resolve the promise with a value.
 * @param value Value to resolve with.
 * @return True if this call resolved the promise, false if it was already resolved.
 * @throws std::exception Any exception thrown while converting/storing the value or propagated by
 * resumed continuations (including std::bad_alloc).
 */
template <class T>
   requires(!std::is_void_v<T>)
template <class T2>
   requires(std::convertible_to<T2, T>)
bool
Resolve<T>::operator()(T2&& value) const noexcept(false) {
   return raw_resolver_->Resolve(std::forward<T2>(value));
}

/**
 * @brief Check whether the resolver is still usable.
 * @return True if already resolved, false otherwise.
 */
template <class T>
   requires(!std::is_void_v<T>)
Resolve<T>::
operator bool() const noexcept {
   return raw_resolver_->Done();
}

template <class T>
   requires(!std::is_void_v<T>)
std::shared_ptr<Resolve<T>>
Resolve<T>::Create(std::shared_ptr<Resolver<T>> resolver) noexcept(false) {
   /** @brief Helper enabling std::make_shared on the protected Resolve constructor. */
   struct MakeSharedEnabler : public Resolve<T> {
      MakeSharedEnabler(std::shared_ptr<Resolver<T>> resolver) noexcept
         : Resolve<T>(std::move(resolver)) {}
   };
   return std::make_shared<MakeSharedEnabler>(std::move(resolver));
}

}  // namespace promise
