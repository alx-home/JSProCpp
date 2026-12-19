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

#include "promise.h"

#include <cassert>
#include <optional>
#include <utility>

/**
 * @brief Constructs a new StatePromise with a fresh promise state.
 * @throws std::bad_alloc When allocating the internal promises or handles fails.
 */
StatePromise::StatePromise() noexcept(false)
   : StatePromise(
       [] {  // GCOVR_EXCL_LINE
          auto [promise, resolve, reject] = Promise<void>::Create();
          return std::make_tuple(std::move(promise), resolve, reject);
       }(),
       [] {  // GCOVR_EXCL_LINE
          auto [promise, resolve, reject] = Promise<void>::Create();
          return std::make_tuple(std::move(promise), resolve, reject);
       }()
     ) {}

/** @brief Constructs a StatePromise from pre-created promise components. */
StatePromise::StatePromise(
  std::tuple<
    Promise<void>,
    std::shared_ptr<promise::Resolve<void>>,
    std::shared_ptr<promise::Reject>>&& ready_promise,
  std::tuple<
    Promise<void>,
    std::shared_ptr<promise::Resolve<void>>,
    std::shared_ptr<promise::Reject>>&& done_promise
) noexcept
   : ready_promise_(std::move(std::get<0>(ready_promise)))
   , ready_resolve_(std::move(std::get<1>(ready_promise)))
   , done_promise_(std::move(std::get<0>(done_promise)))
   , done_resolve_(std::move(std::get<1>(done_promise))) {}

/**
 * @brief Marks the state promise as done during destruction.
 * @throws std::exception Any exception propagated while unblocking pending waiters (including
 * std::bad_alloc).
 */
StatePromise::~StatePromise() noexcept(false) { Done(); }

/**
 * @brief Get the promise resolved when Ready() is called.
 * @throws std::system_error When locking the StatePromise mutex fails.
 */
Promise<void>
StatePromise::WaitReady() const noexcept(false) {
   std::scoped_lock lock{mutex_};
   return ready_promise_;
}

/**
 * @brief Get the promise resolved when Done() is called.
 * @throws std::system_error When locking the StatePromise mutex fails.
 */
Promise<void>
StatePromise::WaitDone() const noexcept(false) {
   std::scoped_lock lock{mutex_};
   return done_promise_;
}

/**
 * @brief Get the promise resolved when either Ready() or Done() is called.
 * @throws std::system_error When locking the StatePromise mutex fails.
 * @throws std::bad_alloc When allocating the race promise fails.
 */
Promise<void>
StatePromise::Wait() const noexcept(false) {
   auto [done, ready] = [this] {
      std::scoped_lock lock{mutex_};
      return std::make_pair(done_promise_, ready_promise_);
   }();

   return promise::Race(std::move(done), std::move(ready));
}

/**
 * @brief Get the promise resolved when either Ready() or Done() is called.
 * @throws std::system_error When locking the StatePromise mutex fails.
 * @throws std::bad_alloc When allocating the race or rejection continuation fails.
 */
Promise<void>
StatePromise::WaitWithReject() const noexcept(false) {
   auto [done, ready] = [this] {
      std::scoped_lock lock{mutex_};
      return std::make_pair(done_promise_, ready_promise_);
   }();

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
   auto done = [this] {  // GCOVR_EXCL_LINE
      std::scoped_lock lock{mutex_};
      return done_promise_;
   }();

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
   (*done)();

   if (resolve_ready) {
      assert(ready);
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
         auto [new_ready, new_ready_resolve, new_ready_reject] = Promise<void>::Create();
         auto [new_done, new_done_resolve, new_done_reject]    = Promise<void>::Create();
         (void)new_ready_reject;
         (void)new_done_reject;

         retired_ready.emplace(std::move(ready_promise_));
         retired_done.emplace(std::move(done_promise_));

         ready_promise_ = std::move(new_ready);
         ready_resolve_ = std::move(new_ready_resolve);
         done_promise_  = std::move(new_done);
         done_resolve_  = std::move(new_done_resolve);
         ready_         = false;
         done_          = false;
      } else if (ready_) {
         auto [new_ready, new_ready_resolve, new_ready_reject] = Promise<void>::Create();
         (void)new_ready_reject;

         retired_ready.emplace(std::move(ready_promise_));

         ready_promise_ = std::move(new_ready);
         ready_resolve_ = std::move(new_ready_resolve);
         ready_         = false;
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
