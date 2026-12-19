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
#include "promise.h"
#include "CVPromise.h"

#include <cassert>

/**
 * @brief Constructs a new CVPromise with a fresh promise state.
 * @throws std::bad_alloc When allocating the promise state or handles fails.
 */
CVPromise::CVPromise() noexcept(false)
   : CVPromise([] {  // GCOVR_EXCL_LINE
      auto [promise, resolve, reject] = Promise<void>::Create();
      return std::make_tuple(std::move(promise), resolve, reject);
   }()) {}

/** @brief Constructs a CVPromise from pre-created promise components.
 *
 * @param cv Tuple containing the promise, resolve callback, and reject callback.
 */
CVPromise::CVPromise(
  std::tuple<
    Promise<void>,
    std::shared_ptr<promise::Resolve<void>>,
    std::shared_ptr<promise::Reject>>&& cv
) noexcept
   : promise_(std::move(std::get<0>(cv)))
   , resolve_(std::move(std::get<1>(cv)))
   , reject_(std::move(std::get<2>(cv))) {}

/** @brief Rejects the promise with End on destruction.
 *
 * This ensures pending waiters are released instead of blocking indefinitely.
 * @throws std::bad_alloc When allocating the End exception used to reject pending waiters fails.
 */
CVPromise::~CVPromise() noexcept(false) {
   auto const reject = [this] {
      std::shared_lock lock{mutex_};
      assert(reject_);
      return reject_;
   }();

   assert(reject);
   reject->Apply<End>();
}

/** @brief Returns the current waitable promise.
 *
 * @return A copy of the underlying Promise<void>.
 * @throws std::system_error When locking the CVPromise mutex fails.
 */
CVPromise::
operator Promise<void>() const noexcept(false) {
   std::shared_lock lock{mutex_};
   return promise_;
}

/** @brief Returns the current waitable promise.
 *
 * @return A copy of the underlying Promise<void>.
 * @throws std::system_error When locking the CVPromise mutex fails.
 */
Promise<void>
CVPromise::Wait() const noexcept(false) {
   std::shared_lock lock{mutex_};
   return promise_;
}

/** @brief Returns the current waitable promise.
 *
 * @return A copy of the underlying Promise<void>.
 * @throws std::system_error When locking the CVPromise mutex fails.
 * @throws std::exception Any exception propagated while preparing the lock reacquisition.
 */
Promise<void>
CVPromise::Wait(promise::LockGuard& lock) const noexcept(false) {
   auto promise = [this] {  // GCOVR_EXCL_LINE
      std::shared_lock cv_lock{mutex_};
      return promise_;
   }();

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
   std::shared_lock lock{mutex_};
   return promise_;
}

/**
 * @brief Resolves the current promise state.
 * @throws std::bad_alloc When allocating the next wait-cycle promises fails.
 * @throws std::exception Any exception propagated while resolving the previous waiters.
 */
void
CVPromise::Notify() noexcept(false) {
   auto const [resolve, old_promise] = [this] {
      auto [new_promise, new_resolve, new_reject] = Promise<void>::Create();

      std::unique_lock lock{mutex_};
      assert(resolve_);

      auto old_promise  = promise_;
      auto old_resolver = resolve_;

      promise_ = std::move(new_promise);
      resolve_ = std::move(new_resolve);
      reject_  = std::move(new_reject);

      return std::make_pair(old_resolver, std::move(old_promise));
   }();

   assert(resolve);
   (*resolve)();
   assert(old_promise.Done());
}

/**
 * @brief Checks if the promise has been resolved.
 * @throws std::system_error When locking the CVPromise mutex fails.
 */
bool
CVPromise::Resolved() const noexcept(false) {
   std::shared_lock lock{mutex_};
   return promise_.Resolved();
}

/**
 * @brief Checks if the promise has been rejected.
 * @throws std::system_error When locking the CVPromise mutex fails.
 */
bool
CVPromise::Rejected() const noexcept(false) {
   std::shared_lock lock{mutex_};
   return promise_.Rejected();
}
