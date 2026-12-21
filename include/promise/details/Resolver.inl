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

#include "../core/Reject.h"
#include "../core/Resolve.h"
#include "../core/Resolver.h"

#include <utils/Scoped.h>
#include <algorithm>
#include <cassert>
#include <exception>
#include <memory>
#include <mutex>
#include <utility>

namespace promise {

template <class T, bool WITH_RESOLVER>
class Handle;

template <class T>
class ValuePromise;

namespace details {

/**
 * @brief Single allocation holding a resolver and its resolve/reject handles.
 *
 * Embedding the handles next to the resolver state lets `Create()` return aliasing shared
 * pointers that all share one control block, instead of allocating a control block per handle.
 *
 * @tparam T Promise value type.
 */
template <class T>
struct ResolverBlock : public Resolver<T> {
   /** @brief Construct the resolver and its non-owning resolve/reject handles. */
   ResolverBlock() noexcept
      : Resolver<T>()
      , resolve_(this)
      , reject_(this) {}

   /** @brief Resolve handle forwarding to this block's resolver state. */
   Resolve<T> resolve_;
   /** @brief Reject handle forwarding to this block's resolver state. */
   Reject reject_;
};

}  // namespace details

/**
 * @brief Create resolver state and its public resolve/reject handles.
 *
 * All three handles share a single control block (`details::ResolverBlock<T>`).
 *
 * @return Tuple of resolver state, resolve handle, and reject handle.
 *
 * @throws std::bad_alloc When the resolver state or its handles cannot be allocated.
 */
template <class T>
constexpr std::
  tuple<std::shared_ptr<Resolver<T>>, std::shared_ptr<Resolve<T>>, std::shared_ptr<Reject>>
  Resolver<T>::Create() noexcept(false) {
   auto block = std::make_shared<details::ResolverBlock<T>>();

   std::shared_ptr<Resolver<T>>         resolver = block;
   std::shared_ptr<promise::Resolve<T>> resolve{block, &block->resolve_};
   std::shared_ptr<promise::Reject>     reject{block, &block->reject_};

   block->resolve_.BindSharedFromThis(resolve);
   block->reject_.BindSharedFromThis(reject);

   return std::make_tuple(std::move(resolver), std::move(resolve), std::move(reject));
}

/**
 * @brief Check if the resolver is already resolved.
 * @return True if already resolved, false otherwise.
 */
template <class T>
[[nodiscard]] bool
Resolver<T>::Done() const noexcept {
   // Lock-free on purpose: Done() is called from inside Resolve()/Reject() while that call already
   // holds the promise mutex, and from other threads through Resolve<T>::operator bool() without
   // needing a live promise. Locking here would deadlock the first case and assert/dangle in the
   // second.
   //
   // Default (sequentially consistent) ordering: Done() is a public query and does not know the
   // caller's context, so it does not assume a weaker order. The publication of `resolved_` in
   // Resolve()/Reject() is sequenced with the stored value/exception, so a caller that observes
   // `true` here may safely inspect the result (the value/exception is immutable once set).
   return resolved_.load();
}

/**
 * @brief Resolve the promise with a value.
 * @param value Value to resolve with.
 * @return True if this call resolved the promise, false if it was already resolved.
 * @throws std::exception Any exception thrown while constructing/storing the value, while locking
 * the promise state (std::system_error), or propagated by resumed continuations (including
 * std::bad_alloc).
 */
template <class T>
template <class TT>
   requires(!std::is_void_v<T> && std::is_convertible_v<TT, T>)
bool
Resolver<T>::Resolve(TT&& value) noexcept(false) {
   return std::visit(
     [&](auto&& promise_) {
        if (resolving_.exchange(true)) {
           return false;
        }

        auto const promise = promise_.lock();
        if (!promise) {              // GCOVR_EXCL_BR_LINE
           resolving_.store(false);  // GCOVR_EXCL_LINE
           return false;             // GCOVR_EXCL_LINE
        }

        try {
           std::unique_lock lock{promise->mutex_};

           assert(!resolved_.load());
           assert(!exception_);
           ResolverValue<T>::value_.emplace(std::forward<TT>(value));
           resolved_.store(true);

           promise->OnResolved(lock);
           return true;
        } catch (...) {
           // If constructing or storing the value failed, release the claim so the promise can
           // still be resolved later or rejected instead of becoming permanently pending. Once
           // `resolved_` is published the state is terminal and must not be rolled back.
           if (!resolved_.load()) {  // GCOVR_EXCL_BR_LINE
              resolving_.store(false);
           }

           throw;
        }
     },
     promise_
   );
}

/**
 * @brief Resolve the promise with a value.
 * @return True if this call resolved the promise, false if it was already resolved.
 * @throws std::exception Any exception propagated by resumed continuations or std::system_error
 * when locking the promise state fails.
 */
template <class T>
template <class...>
   requires(std::is_void_v<T>)
bool
Resolver<T>::Resolve() noexcept(false) {
   return std::visit(
     [&](auto&& promise_) {
        if (resolving_.exchange(true)) {
           return false;
        }

        auto const promise = promise_.lock();
        if (!promise) {              // GCOVR_EXCL_BR_LINE
           resolving_.store(false);  // GCOVR_EXCL_LINE
           return false;             // GCOVR_EXCL_LINE
        }

        std::unique_lock lock{promise->mutex_};

        assert(!resolved_.load());
        assert(!ResolverValue<T>::value_is_set_);
        assert(!exception_);
        ResolverValue<T>::value_is_set_ = true;
        resolved_.store(true);

        promise->OnResolved(lock);
        return true;
     },
     promise_
   );
}

/**
 * @brief Reject the promise with an exception and a shared resolved flag.
 * @param exception Exception to store.
 * @param resolved Shared resolved flag.
 * @return True if this call rejected the promise, false if it was already rejected.
 * @throws std::exception Any exception thrown by the EXCEPTION constructor or propagated by resumed
 * continuations; std::bad_alloc when capturing the exception fails.
 */
template <class T>
template <class EXCEPTION, class... ARGS>
bool
Resolver<T>::Reject(ARGS&&... args) noexcept(false) {
   return Reject(std::make_exception_ptr(EXCEPTION(std::forward<ARGS>(args)...)));
}

/**
 * @brief Reject the promise with an exception and a shared resolved flag.
 * @param exception Exception to store.
 * @return True if this call rejected the promise, false if it was already rejected.
 * @throws std::exception Any exception propagated by resumed continuations; std::system_error when
 * locking the promise state fails.
 */
template <class T>
bool
Resolver<T>::Reject(std::exception_ptr exception) noexcept(false) {
   return std::visit(
     [&](auto&& promise_) {
        if (resolving_.exchange(true)) {
           return false;
        }

        auto const promise = promise_.lock();
        if (!promise) {              // GCOVR_EXCL_BR_LINE
           resolving_.store(false);  // GCOVR_EXCL_LINE
           return false;             // GCOVR_EXCL_LINE
        }

        std::unique_lock lock{promise->mutex_};

        assert(!resolved_.load());
        assert(!exception_);
        exception_ = std::move(exception);
        resolved_.store(true);

        promise->OnResolved(lock);
        return true;
     },
     promise_
   );
}

}  // namespace promise
