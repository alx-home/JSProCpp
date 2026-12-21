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

#include <promise.h>

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>

namespace promise::detail {

/**
 * @brief Shared lock state: ownership, FIFO waiter queue and lifetime flag.
 *
 * Held by the Mutex, by every queued waiter's abandon handler and by every LockGuard state, so no
 * raw `Mutex*` is needed to release queued acquisitions or hand off ownership even after the Mutex
 * object is gone.
 */
struct MutexState : std::enable_shared_from_this<MutexState> {
   /** @brief Lifecycle of one acquisition request. Guarded by `mutex`. */
   enum class Phase {
      QUEUED,    /**< Waiting in `waiters`. */
      GRANTED,   /**< Ownership was transferred to this waiter; resolution is in flight. */
      SETTLED,   /**< Promise completed and ownership resolved. */
      CANCELLED, /**< Cancelled while still queued. */
   };

   /** @brief One queued acquisition. */
   struct Waiter {
      std::shared_ptr<Resolve<void>> resolve_{};
      std::shared_ptr<Reject>        reject_{};
      std::exception_ptr             cancel_reason_{};
      std::exception_ptr             destroyed_reason_{};
      Phase                          phase_{Phase::QUEUED};
      bool                           release_after_resolve_{false};
   };

   mutable std::mutex                  mutex_{};
   bool                                owned_{false};
   bool                                closed_{false};
   std::deque<std::shared_ptr<Waiter>> waiters_{};

   /** @brief Enqueue or immediately grant one acquisition.
    * @throws std::bad_alloc When allocating the promise state or queued waiter fails.
    * @throws std::exception When registering the abandon handler fails.
    */
   [[nodiscard]] Promise<void> Lock() noexcept(false);

   /** @brief Release ownership held by a LockGuard or by `Mutex::UnLock()`.
    * @throws std::system_error When locking the shared state fails.
    */
   void UnLock() noexcept(false);

   /** @brief Whether the mutex is currently owned.
    * @throws std::system_error When locking the shared state fails.
    */
   [[nodiscard]] bool OwnsLock() const noexcept(false);

   /** @brief Reject every waiter still queued; called when the Mutex is destroyed. */
   void Close() noexcept;

   /** @brief Cancel a waiter whose promise was abandoned or explicitly cancelled. */
   void CancelWaiter(std::shared_ptr<Waiter> const& waiter, bool abandoned) noexcept;

private:
   /** @brief Outcome of classifying a cancellation request under the state lock. */
   enum class CancelOutcome {
      DONE,          /**< Nothing left to do. */
      REJECT_QUEUED, /**< The waiter was queued and has been unlinked. */
      GRANTED,       /**< The waiter was granted while its owner was abandoned. */
   };

   /** @brief Pop the next queued waiter and mark it Granted. Requires `mutex`. */
   [[nodiscard]] std::shared_ptr<Waiter> PopNextLocked() noexcept;

   /** @brief Resolve @p waiter; if it lost to a cancellation, pass ownership on. */
   void DeliverOrAdvance(std::shared_ptr<Waiter> waiter) noexcept;

   /** @brief Pass ownership to the next queued waiter, or free the mutex if none remains. */
   void AdvanceOwnership() noexcept;

   /** @brief Unlink a queued waiter or decide whether a granted one must be abandoned.
    * Requires `mutex`.
    */
   [[nodiscard]] CancelOutcome
   ClassifyCancelLocked(std::shared_ptr<Waiter> const& waiter, bool abandoned) noexcept;

   /** @brief Reject a waiter that was cancelled while still queued. */
   static void RejectQueued(std::shared_ptr<Waiter> const& waiter) noexcept;

   /** @brief Handle abandonment of a waiter whose grant is already in flight. */
   void AbandonGranted(std::shared_ptr<Waiter> const& waiter) noexcept;

   /** @brief Record a lost resolution race; returns true when ownership must be advanced now. */
   [[nodiscard]] bool MarkReleaseAfterResolve(std::shared_ptr<Waiter> const& waiter) noexcept;
};

/**
 * @brief Shared ownership state of one LockGuard.
 *
 * `flags_` packs the ALIVE and OWNED bits so guard destruction and successful acquisition can race
 * without leaking or double-releasing the lock: whichever side clears ALIVE/OWNED first owns the
 * release.
 *
 * All accesses to `flags_` use the default (sequentially consistent) atomic ordering. These
 * helpers are entered from unrelated threads (the locking continuation, the guard owner, the
 * destructor) and their methods do not know which synchronization context they run in, so they do
 * not assume weaker ordering.
 */
struct LockGuardState : std::enable_shared_from_this<LockGuardState> {
   static constexpr std::uint32_t ALIVE   = 1;
   static constexpr std::uint32_t OWNED   = 2;
   static constexpr std::uint32_t PENDING = 4;

   Mutex*                      mutex_{nullptr};
   std::shared_ptr<MutexState> mutex_state_{};
   LockGuard::UnlockCallback   unlock_{};
   std::atomic<std::uint32_t>  flags_{ALIVE};

   LockGuardState(Mutex& mutex, LockGuard::UnlockCallback unlock) noexcept;
   ~LockGuardState() noexcept;

   LockGuardState(LockGuardState const&) noexcept            = delete;
   LockGuardState& operator=(LockGuardState const&) noexcept = delete;

   /** @brief Acquires the mutex; the returned promise supports cancellation while queued.
    * @throws std::bad_alloc When allocating the acquisition state fails.
    * @throws std::exception When creating the continuation chain fails.
    */
   [[nodiscard]] Promise<void> Lock() noexcept(false);

   /** @brief Whether this guard currently owns the lock. */
   [[nodiscard]] bool OwnsLock() const noexcept;

   /** @brief Release ownership if held (explicit Unlock or state teardown). */
   void Unlock() noexcept;

   /** @brief Called by the LockGuard destructor: marks the guard gone and releases if owned. */
   void OnGuardDestroyed() noexcept;

   /** @brief Claim ownership after acquisition; clears PENDING and fails if already destroyed. */
   [[nodiscard]] bool TryMarkOwned() noexcept;

   /** @brief Clear the pending-acquisition claim after a failed/cancelled acquisition. */
   void ClearPending() noexcept;

   /** @brief Release the underlying mutex using the custom callback or the shared state. */
   void ReleaseMutex() noexcept;
};

/**
 * @brief Holds the inner acquisition of a forwarding operation so outer cancellation can reach it.
 */
struct CancelSlot {
   std::mutex                   mutex_{};
   bool                         cancelled_{false};
   std::optional<Promise<void>> inner_{};

   /** @brief Record the inner promise so later cancellation can reach it.
    * @param promise Inner acquisition promise.
    * @throws std::system_error When locking the slot fails.
    */
   void Set(Promise<void> const& promise) noexcept(false) {
      bool cancel_now = false;
      {
         std::scoped_lock lock{mutex_};
         if (cancelled_) {
            cancel_now = true;
         } else {
            inner_.emplace(promise);
         }
      }

      if (cancel_now) {
         promise.Cancel();
      }
   }

   /** @brief Cancel the recorded inner promise, if any. */
   void Cancel() noexcept {
      std::optional<Promise<void>> target{};
      {
         std::scoped_lock lock{mutex_};
         cancelled_ = true;
         target     = std::move(inner_);
         inner_.reset();
      }

      if (target) {
         target->Cancel();
      }
   }
};

namespace {

/**
 * @brief Returns the shared exception used when a lock wait is cancelled.
 *
 * @return Reference to the process-wide cancellation exception pointer.
 */
std::exception_ptr const&
CancelReason() noexcept {
   static std::exception_ptr const REASON =
     std::make_exception_ptr(Exception{"Mutex lock wait cancelled"});

   return REASON;
}

/**
 * @brief Returns the shared exception used when a lock outlives its mutex.
 *
 * @return Reference to the process-wide destroyed-mutex exception pointer.
 */
std::exception_ptr const&
DestroyedReason() noexcept {
   static std::exception_ptr const REASON = std::make_exception_ptr(Exception{"Mutex destroyed"});
   return REASON;
}

}  // namespace

Promise<void>
MutexState::Lock() noexcept(false) {
   auto [promise, resolve, reject] = Promise<void>::Create();

   bool                    acquired_now = false;
   bool                    was_closed   = false;
   std::shared_ptr<Waiter> waiter{};
   {
      std::scoped_lock lock{mutex_};
      if (closed_) {
         was_closed = true;
      } else if (!owned_) {
         owned_       = true;
         acquired_now = true;
      } else {
         waiter                    = std::make_shared<Waiter>();
         waiter->resolve_          = std::move(resolve);
         waiter->reject_           = std::move(reject);
         waiter->cancel_reason_    = CancelReason();
         waiter->destroyed_reason_ = DestroyedReason();
         waiters_.push_back(waiter);
      }
   }

   if (was_closed) {
      try {
         (*reject)(DestroyedReason());
      } catch (...) {  // GCOVR_EXCL_LINE
      }

      return promise;
   }

   if (acquired_now) {
      try {
         (*resolve)();
      } catch (...) {  // GCOVR_EXCL_LINE
      }

      return promise;
   }

   try {
      // If the last handle of the returned promise is dropped while still queued, cancel the
      // request instead of waiting for (and then leaking) ownership nobody will release.
      promise.OnAbandon([self = shared_from_this(),
                         waiter](bool abandoned) noexcept {  // GCOVR_EXCL_BR_LINE
         self->CancelWaiter(waiter, abandoned);
      });
   } catch (...) {                 // GCOVR_EXCL_LINE
      CancelWaiter(waiter, true);  // GCOVR_EXCL_LINE
      throw;                       // GCOVR_EXCL_LINE
   }

   return promise;
}

std::shared_ptr<MutexState::Waiter>
MutexState::PopNextLocked() noexcept {
   while (!waiters_.empty()) {
      auto waiter = std::move(waiters_.front());
      waiters_.pop_front();

      if (waiter->phase_ != Phase::QUEUED) {  // GCOVR_EXCL_BR_LINE
         continue;                            // GCOVR_EXCL_LINE
      }

      waiter->phase_ = Phase::GRANTED;
      return waiter;
   }

   return {};
}

void
MutexState::DeliverOrAdvance(std::shared_ptr<Waiter> waiter) noexcept {
   for (;;) {
      bool delivered = false;

      try {
         delivered = waiter->resolve_ && (*waiter->resolve_)();  // GCOVR_EXCL_BR_LINE
      } catch (...) {                                            // GCOVR_EXCL_LINE
         delivered = false;                                      // GCOVR_EXCL_LINE
      }

      bool release = false;
      {
         std::scoped_lock lock{mutex_};
         if (waiter->phase_ == Phase::GRANTED) {  // GCOVR_EXCL_BR_LINE
            waiter->phase_ = Phase::SETTLED;
         }

         release = !delivered || waiter->release_after_resolve_;  // GCOVR_EXCL_BR_LINE
      }

      if (delivered && !release) {  // GCOVR_EXCL_BR_LINE
         return;
      }

      // Either the promise was rejected concurrently (grant lost) or its owner was abandoned and
      // GCOVR_EXCL_START race-only ownership hand-off path
      // no consumer took over: pass ownership on.
      std::shared_ptr<Waiter> next{};
      {
         std::scoped_lock lock{mutex_};

         next = PopNextLocked();
         if (!next) {
            owned_ = false;
            return;
         }
      }

      waiter = std::move(next);
      // GCOVR_EXCL_STOP
   }
}
// GCOVR_EXCL_START race-only ownership pass-through

void
MutexState::AdvanceOwnership() noexcept {
   std::shared_ptr<Waiter> next{};
   {
      std::scoped_lock lock{mutex_};

      next = PopNextLocked();
      if (!next) {
         owned_ = false;
         return;
      }
   }

   DeliverOrAdvance(std::move(next));
}
// GCOVR_EXCL_STOP

MutexState::CancelOutcome
MutexState::ClassifyCancelLocked(std::shared_ptr<Waiter> const& waiter, bool abandoned) noexcept {
   if (waiter->phase_ == Phase::QUEUED) {  // GCOVR_EXCL_BR_LINE
      waiter->phase_ = Phase::CANCELLED;

      auto const it = std::ranges::find(waiters_, waiter);
      if (it != waiters_.end()) {  // GCOVR_EXCL_BR_LINE
         waiters_.erase(it);
      }

      return CancelOutcome::REJECT_QUEUED;
   }

   // GCOVR_EXCL_START race-only grant/abandon arbitration
   // Explicit cancellation loses to a grant that is already being delivered: the consumer receives
   // ownership normally. Abandonment (no consumer remains) must make sure ownership is not left
   // with a rejected or unobserved promise.
   if (waiter->phase_ == Phase::GRANTED && abandoned) {
      return CancelOutcome::GRANTED;
   }
   // GCOVR_EXCL_STOP

   return CancelOutcome::DONE;  // GCOVR_EXCL_LINE
}

void
MutexState::RejectQueued(std::shared_ptr<Waiter> const& waiter) noexcept {
   try {
      if (waiter->reject_) {  // GCOVR_EXCL_BR_LINE
         (*waiter->reject_)(waiter->cancel_reason_);
      }
   } catch (...) {  // GCOVR_EXCL_LINE
   }  // GCOVR_EXCL_LINE
}

// GCOVR_EXCL_START race-only grant/abandon arbitration
bool
MutexState::MarkReleaseAfterResolve(std::shared_ptr<Waiter> const& waiter) noexcept {
   std::scoped_lock lock{mutex_};

   if (waiter->phase_ == Phase::SETTLED) {
      return true;
   }

   if (waiter->phase_ == Phase::GRANTED) {
      waiter->release_after_resolve_ = true;
      return false;
   }

   return waiter->phase_ != Phase::CANCELLED;
}
// GCOVR_EXCL_STOP

// GCOVR_EXCL_START race-only grant/abandon arbitration
void
MutexState::AbandonGranted(std::shared_ptr<Waiter> const& waiter) noexcept {
   // Granted + abandoned: try to reject before the grant thread resolves the promise.
   bool rejected = false;
   try {
      rejected = waiter->reject_ && (*waiter->reject_)(waiter->cancel_reason_);
   } catch (...) {
      rejected = false;
   }

   if (rejected) {
      // The grant thread's Resolve now returns false and it passes ownership on.
      return;
   }

   // Resolution won the race. Tell the grant thread to release ownership once it observes this, or
   // release it ourselves if the grant thread already settled.
   if (MarkReleaseAfterResolve(waiter)) {
      AdvanceOwnership();
   }
}
// GCOVR_EXCL_STOP

void
MutexState::CancelWaiter(std::shared_ptr<Waiter> const& waiter, bool abandoned) noexcept {
   CancelOutcome outcome = CancelOutcome::DONE;
   {
      std::scoped_lock lock{mutex_};
      outcome = ClassifyCancelLocked(waiter, abandoned);
   }

   if (outcome == CancelOutcome::REJECT_QUEUED) {  // GCOVR_EXCL_BR_LINE
      RejectQueued(waiter);
   }
   // GCOVR_EXCL_START race-only grant/abandon arbitration
   else if (outcome == CancelOutcome::GRANTED) {
      AbandonGranted(waiter);
   }
   // GCOVR_EXCL_STOP
}

void
MutexState::UnLock() noexcept(false) {
   std::shared_ptr<Waiter> next{};
   {
      std::scoped_lock lock{mutex_};
      if (!owned_) {  // GCOVR_EXCL_BR_LINE
         assert(false && "Mutex::UnLock called while the mutex is not owned");
         return;
      }

      next = PopNextLocked();
      if (!next) {
         owned_ = false;
         return;
      }
   }

   DeliverOrAdvance(std::move(next));
}

bool
MutexState::OwnsLock() const noexcept(false) {
   std::scoped_lock lock{mutex_};
   return owned_;
}

void
MutexState::Close() noexcept {
   std::deque<std::shared_ptr<Waiter>> pending{};
   {
      std::scoped_lock lock{mutex_};
      if (closed_) {
         return;  // GCOVR_EXCL_LINE
      }
      closed_ = true;

      for (auto& waiter : waiters_) {
         if (waiter && waiter->phase_ == Phase::QUEUED) {  // GCOVR_EXCL_BR_LINE
            waiter->phase_ = Phase::CANCELLED;
            pending.push_back(std::move(waiter));
         }
      }

      waiters_.clear();
   }

   for (auto& waiter : pending) {
      try {
         if (waiter && waiter->reject_) {  // GCOVR_EXCL_BR_LINE
            (*waiter->reject_)(waiter->destroyed_reason_);
         }
      } catch (...) {  // GCOVR_EXCL_LINE
      }
   }
}

LockGuardState::LockGuardState(Mutex& mutex, LockGuard::UnlockCallback unlock) noexcept
   : mutex_(&mutex)
   , mutex_state_(mutex.state_)
   , unlock_(std::move(unlock)) {}

LockGuardState::~LockGuardState() noexcept {
   auto const flags = flags_.exchange(0);
   if ((flags & OWNED) != 0) {  // GCOVR_EXCL_BR_LINE
      ReleaseMutex();           // GCOVR_EXCL_LINE
   }
}

bool
LockGuardState::OwnsLock() const noexcept {
   return (flags_.load() & OWNED) != 0;
}

bool
LockGuardState::TryMarkOwned() noexcept {
   auto flags = flags_.load();
   for (;;) {
      if ((flags & ALIVE) == 0) {
         return false;
      }

      if ((flags & OWNED) != 0) {  // GCOVR_EXCL_BR_LINE
         return false;             // GCOVR_EXCL_LINE
      }

      // Ownership grant and pending-claim release are a single atomic transition so no stale
      // cleanup can clear the PENDING bit of a later acquisition.
      auto const next = (flags & ~PENDING) | OWNED;
      if (flags_.compare_exchange_weak(flags, next)) {  // GCOVR_EXCL_BR_LINE
         return true;
      }
   }
}

void
LockGuardState::ClearPending() noexcept {
   flags_.fetch_and(~PENDING);
}

void
LockGuardState::ReleaseMutex() noexcept {
   try {
      if (unlock_) {
         if (mutex_) {  // GCOVR_EXCL_BR_LINE
            unlock_(*mutex_);
         }
      } else if (mutex_state_) {  // GCOVR_EXCL_BR_LINE
         mutex_state_->UnLock();
      }
   } catch (...) {  // GCOVR_EXCL_LINE
   }
}

void
LockGuardState::Unlock() noexcept {
   auto flags = flags_.load();
   for (;;) {
      if ((flags & OWNED) == 0) {  // GCOVR_EXCL_BR_LINE
         return;                   // GCOVR_EXCL_LINE
      }

      if (flags_.compare_exchange_weak(flags, flags & ~OWNED)) {  // GCOVR_EXCL_BR_LINE
         ReleaseMutex();
         return;
      }
   }
}

void
LockGuardState::OnGuardDestroyed() noexcept {
   auto flags = flags_.load();
   for (;;) {
      auto const next = flags & ~(ALIVE | OWNED | PENDING);
      if (flags_.compare_exchange_weak(flags, next)) {  // GCOVR_EXCL_BR_LINE
         if ((flags & OWNED) != 0) {
            ReleaseMutex();
         }

         return;
      }
   }
}

Promise<void>
LockGuardState::Lock() noexcept(false) {
   // Atomically claim the single pending acquisition slot: a guard can only have one Lock()
   // waiting at a time. A second call while the first is still queued (or once the lock is
   // owned) is rejected instead of queueing another acquisition that would silently re-own the
   // lock later.
   auto flags = flags_.load();
   for (;;) {
      if ((flags & ALIVE) == 0) {
         return Promise<void>::Reject<Exception>("LockGuard is no longer alive");
      }

      if ((flags & OWNED) != 0) {
         return Promise<void>::Reject<Exception>("LockGuard already owns the lock");
      }

      if ((flags & PENDING) != 0) {
         return Promise<void>::Reject<Exception>(
           "LockGuard already has a pending lock acquisition"
         );
      }

      if (flags_.compare_exchange_weak(flags, flags | PENDING)) {  // GCOVR_EXCL_BR_LINE
         break;
      }
   }

   auto self = shared_from_this();
   try {
      auto inner = mutex_state_->Lock();

      auto chained = inner.Then([self]() {
         if (!self->TryMarkOwned()) {
            // The guard was destroyed while the acquisition was in flight: nobody is left to
            // unlock, so release the lock again immediately.
            self->ReleaseMutex();
         }
      });

      // On rejection (cancel while queued, mutex destroyed) the acquisition never owned the
      // lock: release the pending claim and preserve the rejection for the caller.
      auto result = std::move(chained).Catch([self](std::exception_ptr exception) {
         self->ClearPending();
         std::rethrow_exception(exception);
      });

      try {
         result.OnAbandon([inner](bool) noexcept {
            inner.Cancel();
         });
      } catch (...) {     // GCOVR_EXCL_LINE
         inner.Cancel();  // GCOVR_EXCL_LINE
         throw;           // GCOVR_EXCL_LINE
      }

      return result;
   } catch (...) {
      self->ClearPending();  // GCOVR_EXCL_LINE
      throw;                 // GCOVR_EXCL_LINE
   }
}

}  // namespace promise::detail

namespace promise {

Mutex::Mutex() noexcept(false)
   : state_(std::make_shared<detail::MutexState>()) {}

Mutex::~Mutex() noexcept {
   if (state_) {  // GCOVR_EXCL_BR_LINE
      state_->Close();
   }
}

/** @brief Dereferences to the underlying promise.
 *
 * @return A copy of the underlying Promise<void>.
 * @throws std::bad_alloc When allocating the promise state fails.
 */
Promise<void>
Mutex::operator*() noexcept(false) {
   return Lock();
}

/**
 * @brief Acquires the mutex for the current coroutine.
 * @throws std::bad_alloc When allocating the queued waiter fails.
 */
Promise<void>
Mutex::Lock() noexcept(false) {
   return state_->Lock();
}

/**
 * @brief Releases the mutex, allowing other waiters to acquire it.
 * @throws std::system_error When locking the shared mutex state fails.
 */
void
Mutex::UnLock() noexcept(false) {
   state_->UnLock();
}

/**
 * @brief Checks if the mutex is currently owned (locked).
 * @throws std::system_error When locking the shared mutex state fails.
 */
bool
Mutex::OwnsLock() const noexcept(false) {
   return state_->OwnsLock();
}

LockGuard::LockGuard(Mutex& mutex, UnlockCallback unlock) noexcept(false)
   : state_(std::make_shared<detail::LockGuardState>(mutex, std::move(unlock))) {}

/** @brief Creates a LockGuard and acquires the mutex.
 * @throws std::bad_alloc When allocating the guard or promise state fails.
 * @throws std::exception When moving the unlock callback fails.
 */
Promise<LockGuard>
LockGuard::Create(Mutex& mutex, bool defer_lock, UnlockCallback unlock) noexcept(false) {
   auto guard = std::make_shared<LockGuard>(mutex, std::move(unlock));

   if (defer_lock) {
      return Promise<LockGuard>::Resolve(std::move(*guard));
   }

   auto [promise, resolve, reject] = Promise<LockGuard>::Create();

   auto inner = guard->Lock();

   auto chain = inner
                  .Then([guard, resolve = std::move(resolve)]() mutable {  // GCOVR_EXCL_BR_LINE
                     (*resolve)(std::move(*guard));
                  })
                  .Catch([reject = std::move(reject)](std::exception_ptr exception) mutable {
                     (*reject)(std::move(exception));
                  });

   // Keep the inner handle and the continuation chain alive for as long as the returned promise
   // exists; dropping the returned promise cancels the queued acquisition through `inner`.
   try {
      promise.OnAbandon([inner, chain = std::move(chain)](bool) noexcept {
         inner.Cancel();
      });
   } catch (...) {     // GCOVR_EXCL_LINE
      inner.Cancel();  // GCOVR_EXCL_LINE
      throw;           // GCOVR_EXCL_LINE
   }

   return promise;
}

LockGuard::LockGuard(LockGuard&& right) noexcept
   : state_(std::move(right.state_)) {}

LockGuard&
LockGuard::operator=(LockGuard&& right) noexcept {
   if (this != &right) {
      if (state_) {  // GCOVR_EXCL_BR_LINE
         state_->OnGuardDestroyed();
      }

      state_ = std::move(right.state_);
   }

   return *this;
}

/** @brief Destroys the LockGuard, releasing the mutex if owned. */
LockGuard::~LockGuard() noexcept {
   if (state_) {
      state_->OnGuardDestroyed();
   }
}

/** @brief Releases the mutex if owned. */
void
LockGuard::Unlock() noexcept {
   assert(state_);
   assert(state_ && state_->OwnsLock());
   if (!state_) {  // GCOVR_EXCL_BR_LINE
      return;
   }

   state_->Unlock();
}

/** @brief Checks if the LockGuard currently owns the lock. */
bool
LockGuard::OwnsLock() const noexcept {
   return state_ && state_->OwnsLock();
}

/** @brief Acquires the mutex for the current coroutine.
 * @throws std::bad_alloc When allocating the acquisition state fails.
 */
Promise<void>
LockGuard::Lock() noexcept(false) {
   if (!state_) {
      return Promise<void>::Reject<Exception>("LockGuard has no mutex");
   }

   return state_->Lock();
}

Promise<void>
LockGuard::ReacquireAfter(Promise<void> wait) noexcept(false) {
   auto guard_state = state_;
   if (!guard_state) {
      return Promise<void>::Reject<Exception>("LockGuard has no mutex");
   }

   if (guard_state->OwnsLock()) {
      guard_state->Unlock();
   }

   auto slot = std::make_shared<detail::CancelSlot>();

   auto task = std::move(wait).Then([guard_state, slot]() -> Promise<void> {  // GCOVR_EXCL_BR_LINE
      auto inner = guard_state->Lock();
      slot->Set(inner);

      co_await inner;
   });  // GCOVR_EXCL_BR_LINE

   try {
      task.OnAbandon([slot](bool) noexcept {
         slot->Cancel();
      });
   } catch (...) {     // GCOVR_EXCL_LINE
      slot->Cancel();  // GCOVR_EXCL_LINE
      throw;           // GCOVR_EXCL_LINE
   }

   return task;
}

}  // namespace promise
