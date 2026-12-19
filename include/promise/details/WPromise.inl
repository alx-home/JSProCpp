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

#include "../core/WPromise.h"

namespace promise::details {

/**
 * @brief Promise handle that owns shared state and supports co_await.
 *
 * This class is the public-facing handle over the shared promise details. It
 * provides awaitable behavior and exposes state inspection and chaining helpers
 * (Then/Catch/Finally) without revealing whether the underlying promise is
 * resolver-less or resolver-based.
 *
 * @tparam T Value type (or void).
 * @tparam WITH_RESOLVER Whether the promise uses an external resolver.
 *
 * @note Resolver is attached on first start (MakePromise or coroutine
 * initial_suspend).
 * @note State queries (Done/Value/Exception) assume the promise has been
 * started.
 * @throws std::bad_alloc When allocating the resolver for a directly called coroutine fails.
 * @throws std::exception Any exception propagated while resuming the coroutine.
 */
template <class T>
void
WPromise<T>::EnsureStarted() const noexcept(false) {
   std::visit(
     [](auto const& state) constexpr {
        if (state) {
           state->EnsureStarted();
        }
     },
     details_
   );
}

template <class T>
void
WPromise<T>::AddHandles(Details const& details) noexcept {
   std::visit(
     [](auto const& state) constexpr {
        if (state) {
           state->AddHandle();
        }
     },
     details
   );
}

template <class T>
void
WPromise<T>::ReleaseDetails(Details& details) noexcept {
   std::visit(
     [](auto& state) constexpr {
        if (!state) {
           return;
        }

        // Take ownership of the state locally so it stays alive while we inspect it, and clear the
        // handle slot so repeated release (moved-from handles) is a no-op.
        auto       core      = std::move(state);
        auto const remaining = core->RemoveHandle();
        if (remaining != 0) {
           return;  // Other handles still own this promise: not an abandonment.
        }

        // A directly called coroutine starts lazily on first use; dropping its handle is a use.
        try {
           core->EnsureStarted();
        } catch (...) {  // GCOVR_EXCL_LINE
        }

        if (core->IsDetached()) {
           // An explicit Detach() relinquished ownership of this promise: it runs fire-and-forget
           // and keeps itself alive until completion. Dropping remaining handles must not cancel
           // it or report it as abandoned.
           return;
        }

        if (core->IsDone()) {
           return;
        }

        if (core->RetainIfAwaited()) {
           // Registered continuations / co_awaiters are consumers: keep the state alive and let
           // them receive the eventual result instead of cancelling the operation.
           return;
        }

        // Last handle gone and nobody to receive the result: unblock waiters, run the cancellation
        // handler (if any), then wait for the promise to finish as RAII-owning handles always did.
        core->Abandon();
        try {
           core->WaitDone();
        } catch (...) {  // GCOVR_EXCL_LINE
        }
     },
     details
   );
}

template <class T>
WPromise<T>::WPromise(WPromise const& other) noexcept
   : details_(other.details_) {
   AddHandles(details_);
}

template <class T>
WPromise<T>&
WPromise<T>::operator=(WPromise const& other) noexcept {
   if (this != &other) {
      // Add the new reference before releasing the old one: if both handles point at the same
      // state (or another thread races us), the count must never hit zero prematurely.
      Details copy = other.details_;
      AddHandles(copy);
      ReleaseDetails(details_);
      details_ = std::move(copy);
   }

   return *this;
}

template <class T>
WPromise<T>::WPromise(WPromise&& other) noexcept
   : details_(std::move(other.details_)) {}

template <class T>
WPromise<T>&
WPromise<T>::operator=(WPromise&& other) noexcept {
   if (this != &other) {
      ReleaseDetails(details_);
      details_ = std::move(other.details_);
   }

   return *this;
}

template <class T>
WPromise<T>::~WPromise() noexcept {
   ReleaseDetails(details_);
}

template <class T>
template <class FUN>
   requires(function_constructible<FUN>)
WPromise<T>::WPromise(FUN&& fun) noexcept(false)
   : WPromise(MakePromise(std::forward<FUN>(fun))) {}

template <class T>
WPromise<T>::VAwaitable::VAwaitable(WPromise<T>::Details details) noexcept
   : details_(std::move(details)) {}

/**
 * @brief Check if the promise can resume immediately.
 *
 * @return True if ready to resume.
 * @throws std::bad_alloc When lazily starting a directly called coroutine fails.
 * @throws std::exception Any exception propagated by the concrete promise while preparing the
 * await.
 */
template <class T>
bool
WPromise<T>::VAwaitable::await_ready() const noexcept(false) {
   return std::visit(
     [](auto const& details) constexpr {
        assert(details);
        details->EnsureStarted();
        return details->await_ready();
     },
     details_
   );
}

/**
 * @brief Suspend the coroutine and register continuation.
 *
 * @param h Awaiting coroutine handle.
 * @throws std::exception Any exception propagated while registering the awaiting continuation.
 */
template <class T>
bool
WPromise<T>::VAwaitable::await_suspend(std::coroutine_handle<> h) const noexcept(false) {
   return std::visit(
     [h = std::move(h)](auto const& details) constexpr {
        assert(details);
        return details->await_suspend(std::move(h));
     },
     details_
   );
}

/**
 * @brief Resume the await and return or throw.
 *
 * @warning Throws if the promise was rejected.
 *
 * @throws (rejection) Rethrows the exception the promise was rejected with, unchanged.
 * @note VAwaitable is heap-allocated by VPromise::VAwait() and owns itself: it deletes itself after
 *       the awaiting coroutine has resumed. A second await_resume() call would therefore be a
 *       double free, so a type-erased awaitable must be awaited exactly once.
 */
template <class T>
void
WPromise<T>::VAwaitable::await_resume() const noexcept(false) {
   std::unique_ptr<VAwaitable const> const self{this};  // ensure deletion after resume

   std::visit(
     [](auto const& details) constexpr {
        assert(details);
        details->await_resume();
     },
     details_
   );
}

template <class T>
WPromise<T>::Awaitable::Awaitable(Details details) noexcept
   : details_(std::move(details)) {}

/**
 * @brief Check if the promise can resume immediately.
 *
 * @return True if ready to resume.
 * @throws std::bad_alloc When lazily starting a directly called coroutine fails.
 * @throws std::system_error When locking the promise mutex fails.
 */
template <class T>
bool
WPromise<T>::Awaitable::await_ready() const noexcept(false) {
   return std::visit(
     [](auto const& details) constexpr {
        assert(details);
        details->EnsureStarted();
        return details->await_ready();
     },
     details_
   );
}

/**
 * @brief Suspend the coroutine and register continuation.
 *
 * @param h Awaiting coroutine handle.
 * @throws std::exception Any exception propagated while registering the awaiting continuation.
 */
template <class T>
bool
WPromise<T>::Awaitable::await_suspend(std::coroutine_handle<> h) const noexcept(false) {
   return std::visit(
     [h = std::move(h)](auto const& details) constexpr {
        assert(details);
        return details->await_suspend(std::move(h));
     },
     details_
   );
}

/**
 * @brief Resume the await and return the resolved value or throw.
 *
 * @return Resolved value for non-void promises.
 * @warning Throws if the promise was rejected.
 *
 * @throws (rejection) Rethrows the exception the promise was rejected with, unchanged.
 */
template <class T>
cref_or_void_t<T>
WPromise<T>::Awaitable::await_resume() const noexcept(false) {
   return std::visit(
     [](auto const& details) constexpr -> cref_or_void_t<T> {
        assert(details);
        return details->await_resume();
     },
     details_
   );
}

/**
 * @brief Resume the await and return the resolved value or throw.
 *
 * @return Resolved value for non-void promises.
 * @warning Throws if the promise was rejected.
 *
 * @throws (rejection) Rethrows the exception the promise was rejected with, unchanged.
 */
template <class T>
ref_or_void_t<T>
WPromise<T>::Awaitable::await_resume() noexcept(false) {
   return std::visit(
     [](auto const& details) constexpr -> ref_or_void_t<T> {
        assert(details);
        return details->await_resume();
     },
     details_
   );
}

template <class T>
typename WPromise<T>::Awaitable
WPromise<T>::operator co_await() noexcept {
   return Awaitable{details_};
}

template <class T>
WPromise<T>::Watcher::Watcher(Details details) noexcept
   : details_(std::move(details)) {}

/**
 * @brief Wait for the promise to be awaited.
 *
 * @param current_count Optional current use count to wait from a specific point.
 * @throws std::system_error When locking or waiting on the promise condition variable fails.
 */
template <class T>
void
WPromise<T>::Watcher::WaitAwaited(std::optional<std::size_t> current_count) const noexcept(false) {
   std::visit(
     [current_count](auto const& details) constexpr {
        if (details) {
           details->WaitAwaited(current_count);
        }
     },
     details_
   );
}

/**
 * @brief Wait for the promise to be resolved or rejected.
 * @throws std::system_error When locking or waiting on the promise condition variable fails.
 */
template <class T>
void
WPromise<T>::Watcher::WaitDone() const noexcept(false) {
   std::visit(
     [](auto const& details) constexpr {
        if (details) {
           details->WaitDone();
        }
     },
     details_
   );
}

/**
 * @brief Check if the promise is resolved or rejected.
 *
 * @return True if resolved or rejected.
 * @throws std::bad_alloc When lazily starting a directly called coroutine fails.
 * @throws std::exception Any exception propagated while starting the promise.
 */
template <class T>
[[nodiscard]] bool
WPromise<T>::Watcher::Done() const noexcept(false) {
   return std::visit(
     [](auto const& details) constexpr {
        if (!details) {
           return true;
        }

        std::shared_lock lock{details->mutex_};
        return details->IsDone(lock);
     },
     details_
   );
}

/**
 * @brief Check if the watcher refers to a promise state.
 *
 * @return True when created from a `WPromise`.
 */
template <class T>
[[nodiscard]] bool
WPromise<T>::Watcher::Valid() const noexcept {
   return std::visit(
     [](auto const& details) constexpr {
        return static_cast<bool>(details);
     },
     details_
   );
}

/**
 * @brief Obtain a non-owning observer of the promise state.
 *
 * @return Watcher observing this promise.
 * @throws std::bad_alloc When lazily starting a directly called coroutine fails.
 * @throws std::exception Any exception propagated while starting the promise.
 */
template <class T>
typename WPromise<T>::Watcher
WPromise<T>::Watch() const noexcept(false) {
   EnsureStarted();

   return Watcher{details_};
}

/**
 * @brief Check if the promise is resolved or rejected.
 *
 * @return True if resolved or rejected.
 * @throws std::bad_alloc When lazily starting a directly called coroutine fails.
 * @throws std::exception Any exception propagated while starting the promise.
 */
template <class T>
[[nodiscard]] bool
WPromise<T>::Done() const noexcept(false) {
   EnsureStarted();

   return std::visit(
     [](auto const& details) constexpr {
        assert(details);
        std::shared_lock lock{details->mutex_};
        return details->IsDone(lock);
     },
     details_
   );
}

/**
 * @brief Check if the promise is rejected.
 *
 * @return True if rejected.
 * @throws std::bad_alloc When lazily starting a directly called coroutine fails.
 * @throws std::exception Any exception propagated while starting the promise.
 */
template <class T>
[[nodiscard]] bool
WPromise<T>::Rejected() const noexcept(false) {
   EnsureStarted();

   return std::visit(
     [](auto const& details) constexpr {
        assert(details);
        std::shared_lock lock{details->mutex_};
        return details->IsRejected(lock);
     },
     details_
   );
}

/**
 * @brief Check if the promise is resolved.
 *
 * @return True if resolved.
 * @throws std::bad_alloc When lazily starting a directly called coroutine fails.
 * @throws std::exception Any exception propagated while starting the promise.
 */
template <class T>
[[nodiscard]] bool
WPromise<T>::Resolved() const noexcept(false) {
   EnsureStarted();

   return std::visit(
     [](auto const& details) constexpr {
        assert(details);
        std::shared_lock lock{details->mutex_};
        return details->IsResolved(lock);
     },
     details_
   );
}

/**
 * @brief Get the resolved value (valid only when done and resolved).
 *
 * @return Resolved value.
 *
 * @warning Undefined if called before resolution.
 * @throws std::bad_alloc When lazily starting a directly called coroutine fails.
 * @throws std::exception Any exception propagated while starting the promise.
 */
template <class T>
template <class...>
   requires(!std::is_void_v<T>)
[[nodiscard]] cref_or_void_t<T>
WPromise<T>::Value() const noexcept(false) {
   EnsureStarted();

   return std::visit(
     [](auto const& details) constexpr -> cref_or_void_t<T> {
        assert(details);
        std::shared_lock lock{details->mutex_};

        assert(details->IsDone(lock));
        return details->GetValue(lock);
     },
     details_
   );
}

/**
 * @brief Get the resolved value (valid only when done and resolved).
 *
 * @return Resolved value.
 *
 * @warning Undefined if called before resolution.
 * @throws std::bad_alloc When lazily starting a directly called coroutine fails.
 * @throws std::exception Any exception propagated while starting the promise.
 */
template <class T>
template <class...>
   requires(!std::is_void_v<T>)
[[nodiscard]] ref_or_void_t<T>
WPromise<T>::Value() noexcept(false) {
   EnsureStarted();

   return std::visit(
     [](auto const& details) constexpr -> ref_or_void_t<T> {
        assert(details);
        std::shared_lock lock{details->mutex_};

        assert(details->IsDone(lock));
        return details->GetValue(lock);
     },
     details_
   );
}

/**
 * @brief Get the stored exception (valid when rejected).
 *
 * @return Stored exception pointer.
 * @throws std::bad_alloc When lazily starting a directly called coroutine fails.
 * @throws std::exception Any exception propagated while starting the promise.
 */
template <class T>
[[nodiscard]] std::exception_ptr
WPromise<T>::Exception() const noexcept(false) {
   EnsureStarted();

   return std::visit(
     [](auto const& details) constexpr {
        assert(details);
        std::shared_lock lock{details->mutex_};

        assert(details->IsDone(lock));
        return details->GetException(lock);
     },
     details_
   );
}

/**
 * @brief Get the number of awaiters currently waiting on this promise.
 *
 * @return Number of awaiters.
 * @throws std::bad_alloc When lazily starting a directly called coroutine fails.
 * @throws std::exception Any exception propagated while starting the promise.
 */
template <class T>
[[nodiscard]] std::size_t
WPromise<T>::Awaiters() const noexcept(false) {
   EnsureStarted();

   return std::visit(
     [](auto const& details) constexpr {
        assert(details);
        std::shared_lock lock{details->mutex_};
        return details->Awaiters();
     },
     details_
   );
}

/**
 * @brief Get the total number of awaiter registrations on this promise.
 *
 * @return Total number of awaiter registrations.
 * @throws std::bad_alloc When lazily starting a directly called coroutine fails.
 * @throws std::exception Any exception propagated while starting the promise.
 */
template <class T>
[[nodiscard]] std::size_t
WPromise<T>::UseCount() const noexcept(false) {
   EnsureStarted();

   return std::visit(
     [](auto const& details) constexpr {
        assert(details);
        return details->UseCount();
     },
     details_
   );
}

/**
 * @brief Wait for the promise to be awaited.
 *
 * @param current_count Optional current use count to wait from a specific
 * point.
 * @throws std::bad_alloc When lazily starting a directly called coroutine fails.
 * @throws std::exception Any exception propagated while starting the promise.
 * @throws std::system_error When locking or waiting on the promise condition variable fails.
 */
template <class T>
void
WPromise<T>::WaitAwaited(std::optional<std::size_t> current_count) const noexcept(false) {
   EnsureStarted();

   std::visit(
     [current_count](auto const& details) constexpr {
        assert(details);
        details->WaitAwaited(current_count);
     },
     details_
   );
}

/**
 * @brief Wait for the promise to be resolved or rejected.
 * @throws std::bad_alloc When lazily starting a directly called coroutine fails.
 * @throws std::exception Any exception propagated while starting the promise.
 * @throws std::system_error When locking or waiting on the promise condition variable fails.
 */
template <class T>
void
WPromise<T>::WaitDone() const noexcept(false) {
   EnsureStarted();

   std::visit(
     [](auto const& details) constexpr {
        assert(details);
        details->WaitDone();
     },
     details_
   );
}

/**
 * @brief Register a handler invoked if the last handle is dropped or cancellation is requested.
 *
 * @param handler Callback to run on abandonment or cancellation; may be empty to remove it.
 * @throws std::bad_alloc When lazily starting a directly called coroutine fails.
 * @throws std::exception Any exception propagated while starting the promise.
 */
template <class T>
void
WPromise<T>::OnAbandon(std::move_only_function<void(bool abandoned)> handler) noexcept(false) {
   EnsureStarted();

   std::visit(
     [&](auto& details) constexpr {
        assert(details);
        details->SetAbandonHandler(std::move(handler));
     },
     details_
   );
}

/**
 * @brief Explicitly request cancellation of a pending promise.
 * @throws std::bad_alloc When lazily starting a directly called coroutine fails.
 * @throws std::exception Any exception propagated while starting the promise. Exceptions thrown by
 * the cancellation handler are swallowed.
 */
template <class T>
void
WPromise<T>::Cancel() const noexcept(false) {
   EnsureStarted();

   std::visit(
     [](auto const& details) constexpr {
        assert(details);
        details->RequestCancel();
     },
     details_
   );
}

/**
 * @brief Chain a continuation to run on resolve.
 *
 * @tparam FUN Type of the continuation function.
 * @tparam ARGS Types of arguments to forward to the continuation.
 *
 * @param func Continuation to invoke on resolve.
 * @param args Arguments forwarded to the continuation.
 *
 * @return Chained promise.
 * @note Best practice: store the returned promise or call Detach().
 * @throws std::bad_alloc When allocating promise state or handles fails.
 * @throws std::exception Any exception propagated by the callable, its arguments, or resumed
 * continuations.
 */
template <class T>
template <class FUN, class SELF, class... ARGS>
[[nodiscard("Either store this promise or call Detach()")]] constexpr ThenReturn<FUN>
WPromise<T>::Then(this SELF&& self, FUN&& func, ARGS&&... args) noexcept(false) {
   // Normalize lambdas and functors into a single type to reduce instantiations

   if constexpr (!IS_FUNCTION<FUN> && function_constructible<FUN>) {
      return std::forward<SELF>(self).ThenImpl(
        std::move_only_function<signature_t<FUN>>{std::forward<FUN>(func)},
        std::forward<ARGS>(args)...
      );
   } else {
      return std::forward<SELF>(self).ThenImpl(
        std::forward<FUN>(func), std::forward<ARGS>(args)...
      );
   }
}

/**
 * @brief Chain a continuation to run on resolve.
 *
 * @tparam FUN Type of the continuation function.
 * @tparam ARGS Types of arguments to forward to the continuation.
 *
 * @param func Continuation to invoke on resolve.
 * @param args Arguments forwarded to the continuation.
 *
 * @return Chained promise.
 * @note Best practice: store the returned promise or call Detach().
 * @throws std::bad_alloc When allocating promise state or handles fails.
 * @throws std::exception Any exception propagated by the callable, its arguments, or resumed
 * continuations.
 */
template <class T>
template <class FUN, class SELF, class... ARGS>
[[nodiscard("Either store this promise or call Detach()")]] constexpr ThenReturn<FUN>
WPromise<T>::ThenImpl(this SELF&& self, FUN&& func, ARGS&&... args) noexcept(false) {
   static_assert(
     !function_constructible<FUN> || IS_FUNCTION<FUN>,
     "Then std::move_only_function shall have been explicitly specified."
   );
   self.EnsureStarted();

   return std::visit(
     [&](auto&& details) constexpr {
        assert(details);

        if constexpr (std::is_lvalue_reference_v<SELF>) {
           return details->Then(std::forward<FUN>(func), std::forward<ARGS>(args)...);
        } else {
           // Transfer ownership to next promise
           return std::move(*details).Then(
             std::move(details), std::forward<FUN>(func), std::forward<ARGS>(args)...
           );
        }
     },
     self.details_
   );
}

/**
 * @brief Chain a continuation to run on rejection.
 *
 * @tparam FUN Type of the continuation function.
 * @tparam ARGS Types of arguments to forward to the continuation.
 *
 * @param func Continuation to invoke on rejection.
 * @param args Arguments forwarded to the continuation.
 *
 * @return Chained promise.
 * @note Best practice: store the returned promise or call Detach().
 * @throws std::bad_alloc When allocating promise state or handles fails.
 * @throws std::exception Any exception propagated by the callable, its arguments, or resumed
 * continuations.
 */
template <class T>
template <class FUN, class SELF, class... ARGS>
[[nodiscard("Either store this promise or call Detach()")]] constexpr CatchReturn<T, FUN>
WPromise<T>::Catch(this SELF&& self, FUN&& func, ARGS&&... args) noexcept(false) {
   // Normalize lambdas and functors into a single type to reduce instantiations

   if constexpr (!IS_FUNCTION<FUN> && function_constructible<FUN>) {
      return std::forward<SELF>(self).CatchImpl(
        std::move_only_function<signature_t<FUN>>{std::forward<FUN>(func)},
        std::forward<ARGS>(args)...
      );
   } else {
      return std::forward<SELF>(self).CatchImpl(
        std::forward<FUN>(func), std::forward<ARGS>(args)...
      );
   }
}

/**
 * @brief Chain a continuation to run on rejection.
 *
 * @tparam FUN Type of the continuation function.
 * @tparam ARGS Types of arguments to forward to the continuation.
 *
 * @param func Continuation to invoke on rejection.
 * @param args Arguments forwarded to the continuation.
 *
 * @return Chained promise.
 * @note Best practice: store the returned promise or call Detach().
 * @throws std::bad_alloc When allocating promise state or handles fails.
 * @throws std::exception Any exception propagated by the callable, its arguments, or resumed
 * continuations.
 */
template <class T>
template <class FUN, class SELF, class... ARGS>
[[nodiscard("Either store this promise or call Detach()")]] constexpr CatchReturn<T, FUN>
WPromise<T>::CatchImpl(this SELF&& self, FUN&& func, ARGS&&... args) noexcept(false) {
   static_assert(
     !function_constructible<FUN> || IS_FUNCTION<FUN>,
     "Catch std::move_only_function shall have been explicitly specified."
   );
   self.EnsureStarted();

   return std::visit(
     [&](auto&& details) constexpr {
        assert(details);

        if constexpr (std::is_lvalue_reference_v<SELF>) {
           return details->Catch(std::forward<FUN>(func), std::forward<ARGS>(args)...);
        } else {
           // Transfer ownership to next promise
           return std::move(*details).Catch(
             std::move(details), std::forward<FUN>(func), std::forward<ARGS>(args)...
           );
        }
     },
     self.details_
   );
}

/**
 * @brief Chain a continuation that runs regardless of outcome.
 *
 * @tparam FUN Type of the continuation function.
 *
 * @param func Continuation to invoke after resolve or reject.
 *
 * @return Chained promise.
 * @note Best practice: store the returned promise or call Detach().
 * @throws std::bad_alloc When allocating promise state or handles fails.
 * @throws std::exception Any exception propagated by the callable, its arguments, or resumed
 * continuations.
 */
template <class T>
template <class FUN, class SELF>
[[nodiscard("Either store this promise or call Detach()")]] constexpr FinallyReturn<T>
WPromise<T>::Finally(this SELF&& self, FUN&& func) noexcept(false) {
   // Normalize lambdas and functors into a single type to reduce instantiations

   if constexpr (!IS_FUNCTION<FUN> && function_constructible<FUN>) {
      return std::forward<SELF>(self).FinallyImpl(
        std::move_only_function<signature_t<FUN>>{std::forward<FUN>(func)}
      );
   } else {
      return std::forward<SELF>(self).FinallyImpl(std::forward<FUN>(func));
   }
}

/**
 * @brief Chain a continuation that runs regardless of outcome.
 *
 * @tparam FUN Type of the continuation function.
 *
 * @param func Continuation to invoke after resolve or reject.
 *
 * @return Chained promise.
 * @note Best practice: store the returned promise or call Detach().
 * @throws std::bad_alloc When allocating promise state or handles fails.
 * @throws std::exception Any exception propagated by the callable, its arguments, or resumed
 * continuations.
 */
template <class T>
template <class FUN, class SELF>
[[nodiscard("Either store this promise or call Detach()")]] constexpr FinallyReturn<T>
WPromise<T>::FinallyImpl(this SELF&& self, FUN&& func) noexcept(false) {
   static_assert(
     !function_constructible<FUN> || IS_FUNCTION<FUN>,
     "Finally std::move_only_function shall have been explicitly specified."
   );
   self.EnsureStarted();

   return std::visit(
     [&](auto&& details) constexpr {
        assert(details);

        if constexpr (std::is_lvalue_reference_v<SELF>) {
           return details->Finally(std::forward<FUN>(func));

        } else {
           // Transfer ownership to next promise
           return std::move(*details).Finally(std::move(details), std::forward<FUN>(func));
        }
     },
     self.details_
   );
}

/**
 * @brief Chain a continuation that runs regardless of outcome.
 *
 * @tparam FUN Type of the continuation function.
 *
 * @param func Continuation to invoke after resolve or reject.
 *
 * @return Chained promise.
 * @note Best practice: store the returned promise or call Detach().
 * @throws std::bad_alloc When allocating the chained promise or continuation fails.
 * @throws std::exception Any exception propagated while registering or invoking the continuation.
 */
template <class T>
template <class T2, class SELF>
[[nodiscard("Either store this promise or call Detach()")]] constexpr WPromise<T2>
WPromise<T>::Race(
  this SELF&&                                  self,
  WPromise<T2>&&                               race_promise,
  std::shared_ptr<promise::Resolve<T2>> const& resolve,
  std::shared_ptr<promise::Reject> const&      reject
) noexcept(false) {
   self.EnsureStarted();

   return std::visit(
     [&](auto&& details) constexpr {
        assert(details);

        if constexpr (std::is_lvalue_reference_v<SELF>) {
           return details->Race(std::move(race_promise), resolve, reject);

        } else {
           // Transfer ownership to next promise
           return std::move(*details).Race(
             std::move(details), std::move(race_promise), resolve, reject
           );
        }
     },
     self.details_
   );
}

/**
 * @brief Create a resolved promise without starting a coroutine.
 *
 * @tparam ARGS Types of arguments to forward to the resolved value constructor.
 *
 * @param args Constructor args for the resolved value (if any).
 *
 * @return Resolved promise.
 * @throws std::bad_alloc When allocating the promise state, value, or handles fails.
 * @throws std::exception Any exception thrown while constructing the resolved value or running
 * resolution callbacks.
 */
template <class T>
template <class... ARGS>
constexpr WPromise<T>
WPromise<T>::Resolve(ARGS&&... args) noexcept(false) {
   return Promise::Resolve(std::forward<ARGS>(args)...);
}

/**
 * @brief Create a rejected promise without starting a coroutine.
 *
 * @tparam ARGS Types of arguments to forward to the rejection value
 * constructor.
 *
 * @param args Constructor args for the rejection value (if any).
 *
 * @return Rejected promise.
 * @throws std::bad_alloc When allocating the promise state, exception, or handles fails.
 * @throws std::exception Any exception thrown while constructing the rejection exception or running
 * rejection callbacks.
 */
template <class T>
template <class... ARGS>
constexpr WPromise<T>
WPromise<T>::Reject(ARGS&&... args) noexcept(false) {
   return Promise::Reject(std::forward<ARGS>(args)...);
}

/**
 * @brief Create a rejected promise without starting a coroutine.
 *
 * @tparam ARGS Types of arguments to forward to the rejection value
 * constructor.
 *
 * @param args Constructor args for the rejection value (if any).
 *
 * @return Rejected promise.
 * @throws std::bad_alloc When allocating the promise state, exception, or handles fails.
 * @throws std::exception Any exception thrown while constructing the rejection exception or running
 * rejection callbacks.
 */
template <class T>
template <class EXCEPTION, class... ARGS>
constexpr WPromise<T>
WPromise<T>::Reject(ARGS&&... args) noexcept(false) {
   return Promise::template Reject<EXCEPTION>(std::forward<ARGS>(args)...);
}

template <class T>
constexpr std::
  tuple<WPromise<T>, std::shared_ptr<promise::Resolve<T>>, std::shared_ptr<promise::Reject>>
  WPromise<T>::Create() noexcept(false) {
   return RPromise::Create();
}

/**
 * @brief Detach so the promise can live independently of this handle.
 *
 * @return Reference to promise details.
 * @note Best practice: detach only when the promise must outlive this handle.
 * @throws std::system_error When locking or waiting on the promise state fails. Exceptions from
 * cancellation handlers are swallowed.
 */
template <class T>
void
WPromise<T>::Detach() && noexcept(false) {
   this->EnsureStarted();

   return std::visit(
     [&](auto&& details) constexpr {
        assert(details);
        auto& details_ref = *details;
        std::move(details_ref).Detach(std::move(details));
     },
     details_
   );
}

/**
 * @brief Type-erased detach for VPromise.
 * @throws std::system_error When locking or waiting on the promise state fails. Exceptions from
 * cancellation handlers are swallowed.
 */
template <class T>
void
WPromise<T>::VDetach() && noexcept(false) {
   static_cast<WPromise&&>(*this).Detach();
}

/**
 * @brief Convert to a shared pointer of a type-erased promise.
 *
 * @tparam TYPE Type of the type-erased promise (defaults to VPromise).
 *
 * @return Shared pointer to a type-erased promise.
 * @throws std::bad_alloc When allocating the type-erased handle fails.
 * @throws std::exception Any exception propagated while lazily starting the promise.
 */
template <class T>
template <class TYPE>
[[nodiscard]] std::shared_ptr<TYPE>
WPromise<T>::ToPointer() && noexcept(false) {
   this->EnsureStarted();

   return std::shared_ptr<TYPE>(static_cast<TYPE*>(new WPromise{std::move(details_)}));  // GCOVR_EXCL_BR_LINE
}

/**
 * @brief Type-erased awaitable for VPromise.
 *
 * @return Reference to a type-erased awaitable wrapper.
 * @throws std::bad_alloc When allocating the type-erased awaitable fails.
 */
template <class T>
VPromise::Awaitable&
WPromise<T>::VAwait() noexcept(false) {
   return *new VAwaitable{details_};  // GCOVR_EXCL_BR_LINE
}

/**
 * @brief Construct from shared promise details.
 *
 * @tparam WITH_RESOLVER Whether the promise uses an external resolver.
 *
 * @param details Shared promise state.
 */
template <class T>
template <bool WITH_RESOLVER>
WPromise<T>::WPromise(std::shared_ptr<promise::details::Promise<T, WITH_RESOLVER>> details) noexcept
   : details_(std::move(details)) {
   // Creating a handle around an existing state adds one owning reference.
   AddHandles(details_);
}

/**
 * @brief Construct from shared promise details.
 *
 * This constructor adopts the reference already owned by the caller's moved-from handle (used by
 * `ToPointer()`), so it deliberately does not increment the handle count.
 *
 * @param details Shared promise state.
 */
template <class T>
WPromise<T>::WPromise(Details details) noexcept
   : details_(std::move(details)) {}

/**
 * @brief Detach so the promise can live independently of this handle.
 * @return Reference to promise details.
 * @note Best practice: detach only when the promise must outlive this handle.
 * @throws std::system_error When locking or waiting on the promise state fails. Exceptions thrown
 * by an abandon/cancellation handler are swallowed internally.
 */
// GCOVR_EXCL_START - internal detach hook of the coroutine promise object; runtime users hold a
// WPromise handle, so this path only exists for compile-time instantiation checks.
template <class T, bool WITH_RESOLVER>
Promise<T, WITH_RESOLVER>&
IPromise<T, WITH_RESOLVER>::Detach() && noexcept(false) {
   using Promise = std::shared_ptr<promise::details::Promise<T, WITH_RESOLVER>>;

   auto& details_ptr = std::get<Promise>(this->details_);

   assert(details_ptr);
   auto& details = *details_ptr;
   details.EnsureStarted();

   return std::move(details).Detach(std::move(details_ptr));
}
// GCOVR_EXCL_STOP

/**
 * @brief Start a resolver-less promise.
 * @return This promise handle (lvalue) or detached handle (rvalue).
 * @note Best practice: keep or detach the handle immediately after starting.
 * @throws std::exception Any exception propagated while starting the coroutine.
 */
template <class T, bool WITH_RESOLVER>
template <class SELF>
   requires(!WITH_RESOLVER)
Promise<T, WITH_RESOLVER>&
IPromise<T, WITH_RESOLVER>::operator()(this SELF&& self) noexcept(false) {
   using Promise = std::shared_ptr<promise::details::Promise<T, WITH_RESOLVER>>;

   assert(std::holds_alternative<Promise>(self.details_));
   (*std::get<Promise>(self.details_))();

   if constexpr (std::is_lvalue_reference_v<SELF>) {
      return self;
   } else {
      return std::move(self).Detach();
   }
}

/**
 * @brief Start a resolver-style promise with a resolver.
 * @param resolver Resolver to drive the promise.
 * @return This promise handle (lvalue) or detached handle (rvalue).
 * @note Best practice: keep or detach the handle immediately after starting.
 * @throws std::exception Any exception propagated while attaching the resolver or starting the
 * coroutine.
 */
template <class T, bool WITH_RESOLVER>
template <class SELF>
   requires(WITH_RESOLVER)
Promise<T, WITH_RESOLVER>&
IPromise<T, WITH_RESOLVER>::operator()(
  this SELF&&                             self,
  std::unique_ptr<promise::Resolver<T>>&& resolver
) noexcept(false) {
   using Promise = std::shared_ptr<promise::details::Promise<T, WITH_RESOLVER>>;
   assert(std::holds_alternative<Promise>(self.details_));
   (*std::get<Promise>(self.details_))(std::move(resolver));

   if constexpr (std::is_lvalue_reference_v<SELF>) {
      return self;
   } else {
      return std::move(self).Detach();
   }
}

/**
 * @brief Construct from coroutine handle.
 * @param handle Coroutine handle.
 * @throws std::bad_alloc When allocating the shared promise state fails.
 */
template <class T, bool WITH_RESOLVER>
IPromise<T, WITH_RESOLVER>::IPromise(Details::handle_type handle) noexcept(false)
   : WPromise<T>{std::shared_ptr<Details>{[&handle]() constexpr {
      /** @brief Helper enabling std::make_shared on the protected Promise constructor. */
      struct MakeSharedFriend : Details {
         /**
          * @brief Adopt a coroutine handle.
          * @param handle Coroutine handle to adopt.
          * @throws std::bad_alloc When allocating the promise resolver state fails.
          * @throws std::system_error When locking the promise state fails.
          */
         MakeSharedFriend(Details::handle_type handle) noexcept(false)
            : Details(std::move(handle)) {}
      };

      return std::make_shared<MakeSharedFriend>(std::move(handle));
   }()}} {}

/**
 * @brief Get a type-erased awaitable wrapper.
 *
 * @return Reference to a heap-allocated awaitable wrapper.
 * @warning The wrapper is deleted in await_resume.
 * @throws std::bad_alloc When the awaitable wrapper cannot be allocated.
 */
template <class T, bool WITH_RESOLVER>
VPromise::Awaitable&
Promise<T, WITH_RESOLVER>::VAwait() noexcept(false) {
   return *new WPromise<T>::VAwaitable{this->shared_from_this()};  // GCOVR_EXCL_BR_LINE
}

}  // namespace promise::details
