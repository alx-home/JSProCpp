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

#include "StatePromise.h"

#include <promise.h>

#include <cassert>
#include <optional>
#include <tuple>
#include <utility>

/**
 * @brief Constructs a new StatePromise with a fresh promise state.
 *
 * The initial state is neither ready nor done. Internal wait cycles are allocated lazily on
 * the first waiter.
 */
StatePromise::StatePromise() noexcept(false) = default;

/**
 * @brief Marks the state promise as done during destruction.
 * @throws std::exception Any exception propagated while unblocking pending waiters (including
 * std::bad_alloc).
 */
StatePromise::~StatePromise() noexcept(false) { Done(); }

/**
 * @brief Returns the wait cycle for a state, creating it on first use.
 *
 * Must be called with `mutex_` held.
 *
 * @param slot Storage of the cycle for the queried state.
 * @param resolver Resolver associated with @p slot.
 * @param reached Whether the state is already reached.
 *
 * @return Pair of the cycle promise and an optional resolver to invoke outside the lock.
 *
 * @throws std::bad_alloc When allocating a missing cycle fails.
 */
std::pair<Promise<void>, std::shared_ptr<promise::Resolve<void>>>
StatePromise::Cycle(
  std::optional<Promise<void>>&            slot,
  std::shared_ptr<promise::Resolve<void>>& resolver,
  bool                                     reached
) const noexcept(false) {
   if (!slot) {
      auto [promise, new_resolve, _] = Promise<void>::Create();

      slot     = std::move(promise);
      resolver = std::move(new_resolve);

      if (reached) {
         // The state was reached before anyone waited: hand the resolver back so the caller can
         // resolve the cycle once the lock is released.
         return {*slot, resolver};
      }
   }

   return {*slot, nullptr};
}

/**
 * @brief Get the promise resolved when Ready() is called.
 * @throws std::system_error When locking the StatePromise mutex fails.
 */
Promise<void>
StatePromise::WaitReady() const noexcept(false) {
   auto [promise, resolve] = [this] {
      std::scoped_lock lock{mutex_};
      return Cycle(ready_promise_, ready_resolve_, done_ || ready_);
   }();

   if (resolve) {
      (*resolve)();
   }

   return promise;
}

/**
 * @brief Get the promise resolved when Done() is called.
 * @throws std::system_error When locking the StatePromise mutex fails.
 */
Promise<void>
StatePromise::WaitDone() const noexcept(false) {
   auto [promise, resolve] = [this] {
      std::scoped_lock lock{mutex_};
      return Cycle(done_promise_, done_resolve_, done_);
   }();

   if (resolve) {
      (*resolve)();
   }

   return promise;
}

/**
 * @brief Get the promise resolved when either Ready() or Done() is called.
 * @throws std::system_error When locking the StatePromise mutex fails.
 * @throws std::bad_alloc When allocating the race promise fails.
 */
Promise<void>
StatePromise::Wait() const noexcept(false) {
   auto [done, ready, done_resolve, ready_resolve] = [this] {
      std::scoped_lock lock{mutex_};
      auto [done, done_resolve]   = Cycle(done_promise_, done_resolve_, done_);
      auto [ready, ready_resolve] = Cycle(ready_promise_, ready_resolve_, done_ || ready_);

      return std::make_tuple(
        std::move(done), std::move(ready), std::move(done_resolve), std::move(ready_resolve)
      );
   }();

   if (done_resolve) {
      (*done_resolve)();
   }

   if (ready_resolve) {
      (*ready_resolve)();
   }

   return promise::Race(std::move(done), std::move(ready));
}

/**
 * @brief Get the promise resolved when either Ready() or Done() is called.
 * @throws std::system_error When locking the StatePromise mutex fails.
 * @throws std::bad_alloc When allocating the race or rejection continuation fails.
 */
Promise<void>
StatePromise::WaitWithReject() const noexcept(false) {
   auto [done, ready, done_resolve, ready_resolve] = [this] {
      std::scoped_lock lock{mutex_};
      auto [done, done_resolve]   = Cycle(done_promise_, done_resolve_, done_);
      auto [ready, ready_resolve] = Cycle(ready_promise_, ready_resolve_, done_ || ready_);

      return std::make_tuple(
        std::move(done), std::move(ready), std::move(done_resolve), std::move(ready_resolve)
      );
   }();

   if (done_resolve) {
      (*done_resolve)();
   }

   if (ready_resolve) {
      (*ready_resolve)();
   }

   // `std::move(done).Then(...)` consumes the snapshot: a pending Promise copy destroyed at the
   // end of this function would block in its destructor.
   return promise::Race(
     std::move(done).Then([] {
        throw End();
     }),
     std::move(ready)
   );
}

/**
 * @brief Waits for the promise to be done with rejection.
 * @throws std::system_error When locking the StatePromise mutex fails.
 * @throws std::bad_alloc When allocating the rejection continuation fails.
 */
[[nodiscard]] Promise<void>
StatePromise::WaitDoneWithReject() const noexcept(false) {
   auto [done, resolve] = [this] {
      std::scoped_lock lock{mutex_};
      return Cycle(done_promise_, done_resolve_, done_);
   }();

   if (resolve) {
      (*resolve)();
   }

   return std::move(done).Then([] {
      throw End();
   });
}

/**
 * @brief Marks the state as ready.
 * @throws std::system_error When locking the StatePromise mutex fails.
 * @throws std::exception Any exception propagated by resumed continuations (including
 * std::bad_alloc).
 */
void
StatePromise::Ready() noexcept(false) {
   std::shared_ptr<promise::Resolve<void>> resolve{};
   {
      std::scoped_lock lock{mutex_};
      if (done_ || ready_) {
         return;
      }

      ready_  = true;
      resolve = ready_resolve_;
   }

   if (!resolve) {
      return;
   }

   // Outside the lock: resolving resumes waiters synchronously and they may call back into this
   // StatePromise (for example Reset()).
   (*resolve)();
}

/**
 * @brief Marks the state as done.
 * @throws std::system_error When locking the StatePromise mutex fails.
 * @throws std::exception Any exception propagated by resumed continuations (including
 * std::bad_alloc).
 */
void
StatePromise::Done() noexcept(false) {
   std::shared_ptr<promise::Resolve<void>> done{};
   std::shared_ptr<promise::Resolve<void>> ready{};
   bool                                    resolve_ready = false;
   {
      std::scoped_lock lock{mutex_};
      if (done_) {
         return;
      }

      done_         = true;
      resolve_ready = !ready_;
      ready_        = true;
      done          = done_resolve_;
      if (resolve_ready) {
         ready = ready_resolve_;
      }
   }

   // Resolve done before ready for WaitWithReject() to reject with End() instead of resolving with
   // void.
   if (done) {
      (*done)();
   }

   if (resolve_ready && ready) {
      (*ready)();
   }
}

/**
 * @brief Reports whether both internal promises reached the done state.
 * @throws std::system_error When locking the StatePromise mutex fails.
 */
bool
StatePromise::IsDone() const noexcept(false) {
   std::scoped_lock lock{mutex_};
   return done_ && ready_;  // GCOVR_EXCL_BR_LINE
}

/**
 * @brief Resets the promises to their initial pending state.
 *
 * Only cycles that exist are replaced; when no waiter ever asked for a cycle, Reset() performs
 * no allocation.
 * @throws std::system_error When locking the StatePromise mutex fails.
 * @throws std::bad_alloc When allocating the next-cycle promises fails.
 */
void
StatePromise::Reset() noexcept(false) {
   std::optional<Promise<void>> retired_ready{};
   std::optional<Promise<void>> retired_done{};

   {
      std::scoped_lock lock{mutex_};

      if (done_) {
         if (ready_promise_) {
            auto [promise, resolve, _] = Promise<void>::Create();

            retired_ready.emplace(std::move(*ready_promise_));
            ready_promise_.emplace(std::move(promise));
            ready_resolve_ = std::move(resolve);
         }

         if (done_promise_) {
            auto [promise, resolve, _] = Promise<void>::Create();

            retired_done.emplace(std::move(*done_promise_));
            done_promise_.emplace(std::move(promise));
            done_resolve_ = std::move(resolve);
         }

         ready_ = false;
         done_  = false;
      } else if (ready_) {
         if (ready_promise_) {
            auto [promise, resolve, _] = Promise<void>::Create();

            retired_ready.emplace(std::move(*ready_promise_));
            ready_promise_.emplace(std::move(promise));
            ready_resolve_ = std::move(resolve);
         }

         ready_ = false;
      }
   }

   // Retired promises may still be pending if a concurrent transition has committed to resolving
   // them and has not run the resolver yet. Detach them so dropping the handles cannot trigger the
   // dropped-handle diagnostic or block; their resolver completes them shortly.
   if (retired_ready) {
      std::move(*retired_ready).Detach();
   }

   if (retired_done) {
      std::move(*retired_done).Detach();
   }
}
