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

/** @brief Constructs a new StatePromise with a fresh promise state. */
StatePromise::StatePromise()
   : StatePromise(
       [] {
          auto [promise, resolve, reject] = Promise<void>::Create();
          return std::make_tuple(std::move(promise), resolve, reject);
       }(),
       [] {
          auto [promise, resolve, reject] = Promise<void>::Create();
          return std::make_tuple(std::move(promise), resolve, reject);
       }()
     ) {}

/** @brief Constructs a StatePromise from pre-created promise components. */
StatePromise::StatePromise(
  std::tuple<
    WPromise<void>,
    std::shared_ptr<promise::Resolve<void>>,
    std::shared_ptr<promise::Reject>>&& ready_promise,
  std::tuple<
    WPromise<void>,
    std::shared_ptr<promise::Resolve<void>>,
    std::shared_ptr<promise::Reject>>&& done_promise
)
   : ready_promise_(std::move(std::get<0>(ready_promise)))
   , ready_resolve_(std::move(std::get<1>(ready_promise)))
   , done_promise_(std::move(std::get<0>(done_promise)))
   , done_resolve_(std::move(std::get<1>(done_promise))) {}

/** @brief Marks the state promise as done during destruction. */
StatePromise::~StatePromise() { Done(); }

/** @brief Get the promise resolved when Ready() is called. */
WPromise<void>
StatePromise::WaitReady() const {
   std::scoped_lock lock{mutex_};
   return ready_promise_;
}

/** @brief Get the promise resolved when Done() is called. */
WPromise<void>
StatePromise::WaitDone() const {
   std::scoped_lock lock{mutex_};
   return done_promise_;
}

/** @brief Get the promise resolved when either Ready() or Done() is called. */
WPromise<void>
StatePromise::Wait() const {
   auto [done, ready] = [this] {
      std::scoped_lock lock{mutex_};
      return std::make_pair(done_promise_, ready_promise_);
   }();

   return promise::Race(std::move(done), std::move(ready));
}

/** @brief Get the promise resolved when either Ready() or Done() is called. */
WPromise<void>
StatePromise::WaitWithReject() const {
   auto [done, ready] = [this] {
      std::scoped_lock lock{mutex_};
      return std::make_pair(done_promise_, ready_promise_);
   }();

   // `std::move(done).Then(...)` consumes the snapshot: a pending WPromise copy destroyed at the
   // end of this function would block in its destructor.
   return promise::Race(
     std::move(done).Then([] {
        throw End();
     }),
     std::move(ready)
   );
}

/** @brief Waits for the promise to be done with rejection. */
[[nodiscard]] WPromise<void>
StatePromise::WaitDoneWithReject() const {
   auto done = [this] {
      std::scoped_lock lock{mutex_};
      return done_promise_;
   }();

   return std::move(done).Then([] {
      throw End();
   });
}

/** @brief Marks the state as ready. */
void
StatePromise::Ready() {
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

/** @brief Marks the state as done. */
void
StatePromise::Done() {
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

/** @brief Reports whether both internal promises reached the done state. */
bool
StatePromise::IsDone() const {
   std::scoped_lock lock{mutex_};
   return done_ && ready_;
}

/** @brief Resets the promises to their initial pending state. */
void
StatePromise::Reset() {
   std::optional<WPromise<void>> retired_ready{};
   std::optional<WPromise<void>> retired_done{};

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
