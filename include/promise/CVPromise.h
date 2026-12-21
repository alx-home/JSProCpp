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

#include "Mutex.h"

#include <memory>
#include <optional>
#include <shared_mutex>
#include <stdexcept>
#include <type_traits>
#include <utility>

/**
 * @brief Coroutine-friendly condition-variable style primitive for async notification.
 *
 * CVPromise allows coroutines to wait for a signal (Notify), and supports resettable wait cycles.
 * - Notify() resolves all current waiters (one-shot signal).
 * - Wait() and operator*() provide awaitable handles for coroutines.
 * - Wait cycles are created lazily on the first waiter, so Notify()/Reject() with no waiters
 *   perform no allocation.
 * - Destroying or rejecting the notifier throws CVPromise::End in waiters.
 *
 * Usage:
 *   - Use Notify() to signal all current waiters.
 *   - Wait() or co_await *cv to await the signal.
 *   - Resolved()/Rejected() to inspect state.
 *   - Destroying the CVPromise rejects outstanding waiters with End.
 */
class CVPromise {
public:
   /**
    * @brief Exception raised when a CVPromise is destroyed.
    *
    * This exception is used to reject pending promises when the CVPromise
    * is destroyed, ensuring that any waiting coroutines are awakened.
    */
   struct End : std::runtime_error {
      /**
       * @brief Construct the terminal End exception.
       *
       * @throws std::bad_alloc When allocating the exception message fails.
       */
      End() noexcept(false)
         : std::runtime_error("Promise ended") {}
   };

   /**
    * @brief Constructs a new CVPromise with a fresh wait state.
    *
    * The wait cycle is allocated lazily on the first call to Wait(), Wait(lock), operator*()
    * or the conversion operator.
    * @throws std::bad_alloc When allocating the promise state or handles fails.
    */
   CVPromise() noexcept(false);

   CVPromise(CVPromise const&) noexcept            = delete;
   CVPromise(CVPromise&&) noexcept                 = delete;
   CVPromise& operator=(CVPromise const&) noexcept = delete;
   CVPromise& operator=(CVPromise&&) noexcept      = delete;

   /**
    * @brief Destroys the condition-variable promise.
    *
    * The destructor rejects the underlying promise with @ref End to wake any
    * pending waiters and prevent coroutines from blocking indefinitely.
    * @throws std::bad_alloc When allocating the End exception used to reject pending waiters fails.
    */
   virtual ~CVPromise() noexcept(false);

   /**
    * @brief Converts the CVPromise to a Promise<void> for co_await.
    * @throws std::system_error When locking the CVPromise mutex fails.
    */
   [[nodiscard]] operator Promise<void>() const noexcept(false);

   /**
    * @brief Gets a Promise<void> that resolves when the CVPromise is resolved or rejected.
    *
    * @return A Promise<void> that resolves when Notify() is called or rejects if
    *          @ref Reject() or the destructor is called.
    * @throws std::system_error When locking the CVPromise mutex fails.
    */
   [[nodiscard]] Promise<void> Wait() const noexcept(false);

   /**
    * @brief Gets a Promise<void> that resolves when the CVPromise is resolved or rejected.
    *
    * @param lock A lock, which will be released before awaiting.
    *
    * @return A Promise<void> that resolves when Notify() is called or rejects if
    *          @ref Reject() or the destructor is called.
    *
    * @note Cancellation of the returned promise only covers the phase after Notify(), while the
    *       lock reacquisition is queued. Dropping its last handle while it is still waiting for
    *       Notify() blocks in the destructor until the CVPromise completes (Notify(), rejection
    *       or destruction), exactly like dropping a pending `Wait()` promise.
    * @throws std::system_error When locking the CVPromise mutex fails.
    * @throws std::exception Any exception propagated while preparing the lock reacquisition.
    */
   [[nodiscard]] Promise<void> Wait(promise::LockGuard& lock) const noexcept(false);

   /**
    * @brief Gets the underlying Promise<void> for direct inspection or co_await.
    * @throws std::system_error When locking the CVPromise mutex fails.
    */
   [[nodiscard]] Promise<void> operator*() const noexcept(false);

   /**
    * @brief Checks if the current wait cycle has been resolved (signaled).
    *
    * Returns false when no wait cycle exists.
    * @throws std::system_error When locking the CVPromise mutex fails.
    */
   bool Resolved() const noexcept(false);
   /**
    * @brief Checks if the current wait cycle has been rejected (rejected, or destroyed).
    *
    * Returns false when no wait cycle exists.
    * @throws std::system_error When locking the CVPromise mutex fails.
    */
   bool Rejected() const noexcept(false);

   /**
    * @brief Notifies all current waiters (one-shot signal).
    *
    * Resolves and drops the current wait cycle, if any; no next cycle is allocated until a
    * new waiter asks for one.
    * @throws std::exception Any exception propagated while resolving the previous waiters.
    */
   void Notify() noexcept(false);

   /** @brief Rejects the promise with a specific exception, rejecting it if it hasn't been resolved
    * or rejected.
    *
    * Rejects and drops the current wait cycle, if any; no next cycle is allocated until a
    * new waiter asks for one.
    *
    * @tparam EXCEPTION The type of exception to reject the promise with.
    * @tparam ARGS The types of arguments to construct the exception with.
    * @param args The arguments to construct the exception with.
    *
    * @throws std::bad_alloc When constructing the exception fails.
    * @throws std::exception Any exception thrown by the EXCEPTION constructor or propagated by
    *         resumed continuations.
    */
   template <class EXCEPTION, class... ARGS>
      requires(std::is_constructible_v<EXCEPTION, ARGS && ...>)
   void Reject(ARGS&&... args) noexcept(false) {
      auto const [reject, old_promise] = [this] {
         std::shared_ptr<promise::Reject> old_reject{};
         std::optional<Promise<void>>     old_promise{};

         std::unique_lock lock{mutex_};
         if (!promise_) {
            return std::make_pair(std::move(old_reject), std::move(old_promise));
         }

         old_promise.emplace(std::move(*promise_));
         promise_.reset();

         old_reject = std::move(reject_);
         resolve_.reset();

         return std::make_pair(std::move(old_reject), std::move(old_promise));
      }();

      if (!reject) {
         return;
      }

      reject->template Apply<EXCEPTION>(std::forward<ARGS>(args)...);
      assert(old_promise && old_promise->Done());
   }

private:
   /**
    * @brief Returns the current wait cycle, creating it on first use.
    *
    * @return A copy of the current Promise<void>, pending until the next Notify/Reject.
    *
    * @throws std::system_error When locking the CVPromise mutex fails.
    * @throws std::bad_alloc When allocating a missing wait cycle fails.
    */
   [[nodiscard]] Promise<void> CurrentCycle() const noexcept(false);

   /** @brief Protects the wait cycle members. */
   mutable std::shared_mutex mutex_;
   /** @brief Current wait cycle; empty until the first waiter or after Notify()/Reject(). */
   mutable std::optional<Promise<void>> promise_{};
   /** @brief Resolver for the current wait cycle; empty when no cycle exists. */
   mutable std::shared_ptr<promise::Resolve<void>> resolve_{};
   /** @brief Rejecter for the current wait cycle; empty when no cycle exists. */
   mutable std::shared_ptr<promise::Reject> reject_{};
};
