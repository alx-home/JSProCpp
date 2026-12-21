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

#include "Mutex.h"
#include "CVPromise.h"

#include <promise.h>
#include <cassert>

/**
 * @brief Constructs a new CVPromise with a fresh promise state.
 *
 * The wait cycle is allocated lazily on the first waiter.
 */
CVPromise::CVPromise() noexcept(false) = default;

/** @brief Rejects the promise with End on destruction.
 *
 * This ensures pending waiters are released instead of blocking indefinitely.
 * @throws std::bad_alloc When allocating the End exception used to reject pending waiters fails.
 */
CVPromise::~CVPromise() noexcept(false) {
   auto const reject = [this] {
      std::shared_lock lock{mutex_};
      return reject_;
   }();

   if (!reject) {
      return;
   }

   reject->Apply<End>();
}

/**
 * @brief Returns the current wait cycle, creating it on first use.
 *
 * @return A copy of the current Promise<void>, pending until the next Notify/Reject.
 *
 * @throws std::system_error When locking the CVPromise mutex fails.
 * @throws std::bad_alloc When allocating a missing wait cycle fails.
 */
Promise<void>
CVPromise::CurrentCycle() const noexcept(false) {
   {
      std::shared_lock lock{mutex_};
      if (promise_) {
         return *promise_;
      }
   }

   std::unique_lock lock{mutex_};
   if (!promise_) {
      auto [new_promise, new_resolve, new_reject] = Promise<void>::Create();

      promise_.emplace(std::move(new_promise));
      resolve_ = std::move(new_resolve);
      reject_  = std::move(new_reject);
   }

   return *promise_;
}

/** @brief Returns the current waitable promise.
 *
 * @return A copy of the underlying Promise<void>.
 * @throws std::system_error When locking the CVPromise mutex fails.
 */
CVPromise::
operator Promise<void>() const noexcept(false) {
   return CurrentCycle();
}

/** @brief Returns the current waitable promise.
 *
 * @return A copy of the underlying Promise<void>.
 * @throws std::system_error When locking the CVPromise mutex fails.
 */
Promise<void>
CVPromise::Wait() const noexcept(false) {
   return CurrentCycle();
}

/** @brief Returns the current waitable promise.
 *
 * @return A copy of the underlying Promise<void>.
 * @throws std::system_error When locking the CVPromise mutex fails.
 * @throws std::exception Any exception propagated while preparing the lock reacquisition.
 */
Promise<void>
CVPromise::Wait(promise::LockGuard& lock) const noexcept(false) {
   auto promise = CurrentCycle();

   // The guard forwards the reacquisition with cancellation support, captures its shared state
   // rather than the guard itself, and handles moved-from guards by returning a rejected promise.
   return lock.ReacquireAfter(std::move(promise));
}

/** @brief Dereferences to the underlying promise.
 *
 * @return A copy of the underlying Promise<void>.
 * @throws std::system_error When locking the CVPromise mutex fails.
 */
Promise<void>
CVPromise::operator*() const noexcept(false) {
   return CurrentCycle();
}

/**
 * @brief Resolves the current promise state.
 *
 * Resolves and drops the current wait cycle, if any; no next cycle is allocated until a
 * new waiter asks for one.
 *
 * @throws std::exception Any exception propagated while resolving the previous waiters.
 */
void
CVPromise::Notify() noexcept(false) {
   auto const [resolve, old_promise] = [this] {
      std::unique_lock lock{mutex_};
      if (!promise_) {
         return std::pair<std::shared_ptr<promise::Resolve<void>>, std::optional<Promise<void>>>{
           nullptr, std::nullopt
         };
      }

      auto old_resolver = std::move(resolve_);
      auto old          = std::move(*promise_);
      promise_.reset();
      reject_.reset();

      return std::make_pair(std::move(old_resolver), std::optional<Promise<void>>{std::move(old)});
   }();

   if (!resolve) {
      return;
   }

   (*resolve)();
   assert(old_promise && old_promise->Done());
}

/**
 * @brief Checks if the current wait cycle has been resolved.
 *
 * Returns false when no wait cycle exists.
 * @throws std::system_error When locking the CVPromise mutex fails.
 */
bool
CVPromise::Resolved() const noexcept(false) {
   std::shared_lock lock{mutex_};
   return promise_ && promise_->Resolved();
}

/**
 * @brief Checks if the current wait cycle has been rejected.
 *
 * Returns false when no wait cycle exists.
 * @throws std::system_error When locking the CVPromise mutex fails.
 */
bool
CVPromise::Rejected() const noexcept(false) {
   std::shared_lock lock{mutex_};
   return promise_ && promise_->Rejected();
}
