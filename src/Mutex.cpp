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

#include <cassert>
#include <functional>
#include <memory>
#include <utility>

namespace promise {

/** @brief Dereferences to the underlying promise.
 *
 * @return A copy of the underlying WPromise<void>.
 */
WPromise<void>
Mutex::operator*() {
   return Lock();
}

/**
 * @brief Acquires the mutex for the current coroutine.
 */
WPromise<void>
Mutex::Lock() {
   auto [promise, resolve, reject] = WPromise<void>::Create();

   auto waiter      = std::make_shared<Waiter>();
   waiter->resolve_ = std::move(resolve);
   waiter->reject_  = std::move(reject);

   bool acquired_now = false;
   {
      std::unique_lock lock{mutex_};
      if (!owned_) {
         owned_       = true;
         acquired_now = true;
      } else {
         waiters_.push_back(waiter);
      }
   }

   if (acquired_now) {
      (*waiter->resolve_)();
      return std::move(promise);
   }

   try {
      // If the caller drops the returned handle while still queued, cancel the request instead
      // of waiting for (and then leaking) ownership that nobody can release.
      promise.OnAbandon([this, waiter]() noexcept {
         CancelWaiter(waiter);
      });
   } catch (...) {
      {
         std::unique_lock lock{mutex_};
         waiter->state_ = Waiter::State::CANCELLED;
      }

      try {
         (*waiter->reject_)(Exception{"Mutex lock wait cancelled"});
      } catch (...) {
      }

      throw;
   }

   return std::move(promise);
}

bool
Mutex::HandOffLocked(std::shared_ptr<Resolve<void>>& next) noexcept {
   while (!waiters_.empty()) {
      auto waiter = std::move(waiters_.front());
      waiters_.pop_front();

      if (waiter->state_ != Waiter::State::WAITING) {
         continue;
      }

      waiter->state_ = Waiter::State::GRANTED;
      next           = std::move(waiter->resolve_);
      return true;
   }

   owned_ = false;
   return false;
}

void
Mutex::CancelWaiter(std::shared_ptr<Waiter> const& waiter) noexcept {
   std::shared_ptr<Resolve<void>> next{};
   bool                           complete = false;
   bool                           handed   = false;

   try {
      std::unique_lock lock{mutex_};
      if (waiter->state_ == Waiter::State::WAITING) {
         waiter->state_ = Waiter::State::CANCELLED;
         complete       = true;
      } else if (waiter->state_ == Waiter::State::GRANTED) {
         waiter->state_ = Waiter::State::RELEASED;
         handed         = HandOffLocked(next);
         complete       = true;
      }
   } catch (...) {
      return;
   }

   if (!complete) {
      return;
   }

   try {
      if (waiter->reject_) {
         (*waiter->reject_)(Exception{"Mutex lock wait cancelled"});
      }
   } catch (...) {
   }

   if (handed && next) {
      try {
         (*next)();
      } catch (...) {
      }
   }
}

/**
 * @brief Releases the mutex, allowing other waiters to acquire it.
 */
void
Mutex::UnLock() {
   std::shared_ptr<Resolve<void>> next{};
   bool                           handed = false;
   {
      std::unique_lock lock{mutex_};
      assert(owned_);
      if (!owned_) {
         return;
      }

      handed = HandOffLocked(next);
   }

   if (handed && next) {
      (*next)();
   }
}

/**
 * @brief Checks if the mutex is currently owned (locked).
 */
bool
Mutex::OwnsLock() const {
   std::scoped_lock lock{mutex_};
   return owned_;
}

/** @brief Constructs a LockGuard associated with a Mutex without acquiring the lock.
 *
 * @param mutex The mutex to associate with this guard.
 * @param unlock Non-throwing callback used by Unlock() and the destructor to release the mutex.
 * This callback can implement a custom release strategy, for example by dispatching the unlock
 * operation to another thread.
 */
LockGuard::State::State(Mutex& mutex, UnlockCallback unlock)
   : mutex_(&mutex)
   , unlock_(std::move(unlock)) {}

LockGuard::State::~State() { Unlock(); }

bool
LockGuard::State::OwnsLock() const noexcept {
   return owned_.load(std::memory_order_acquire);
}

void
LockGuard::State::Unlock() noexcept {
   if (!owned_.exchange(false, std::memory_order_acq_rel)) {
      return;
   }

   assert(mutex_);
   try {
      if (unlock_) {
         unlock_(*mutex_);
      } else if (mutex_) {
         mutex_->UnLock();
      }
   } catch (...) {
   }
}

WPromise<void>
LockGuard::State::Lock() {
   auto self = shared_from_this();
   assert(self);
   assert(mutex_);
   assert(!owned_.load(std::memory_order_acquire));

   return [self]() -> Promise<void> {
      co_await self->mutex_->Lock();

      [[maybe_unused]] bool was_owned = self->owned_.exchange(true, std::memory_order_acq_rel);
      assert(!was_owned && "LockGuard already owns the lock");
   };
}

LockGuard::LockGuard(Mutex& mutex, UnlockCallback unlock)
   : state_(std::make_shared<State>(mutex, std::move(unlock))) {}

/** @brief Creates a LockGuard and acquires the mutex.
 *
 * @param mutex The mutex to lock.
 * @param defer_lock - If true, the LockGuard will be created without acquiring the lock. The
 *                         caller must call Lock() to acquire the mutex.
 *                   - If false (default), the LockGuard will acquire the lock upon creation.
 * @return A promise that resolves to the created LockGuard once the mutex is acquired.
 */
WPromise<LockGuard>
LockGuard::Create(Mutex& mutex, bool defer_lock, UnlockCallback unlock) {
   return [&mutex, defer_lock, unlock = std::move(unlock)]() mutable -> Promise<LockGuard> {
      auto lock = LockGuard(mutex, std::move(unlock));

      if (!defer_lock) {
         co_await lock.Lock();
      }
      co_return lock;
   };
}

/** @brief Move constructor for LockGuard.
 * @param right The LockGuard to move from.
 *
 * @note If this LockGuard currently owns the lock, it will be released before acquiring the new
 * lock. After the move, the source LockGuard will no longer own any lock.
 */
LockGuard::LockGuard(LockGuard&& right) noexcept
   : state_(std::move(right.state_)) {}

/** @brief Move assignment operator for LockGuard.
 * @param right The LockGuard to move from.
 *
 * @return A reference to this LockGuard after the move.
 *
 * @note If this LockGuard currently owns the lock, it will be released before acquiring the new
 * lock. After the move, the source LockGuard will no longer own any lock.
 */
LockGuard&
LockGuard::operator=(LockGuard&& right) noexcept {
   if (this != &right) {
      if (state_) {
         state_->Unlock();
      }

      state_ = std::move(right.state_);
   }

   return *this;
}

/** @brief Destroys the LockGuard, releasing the mutex if owned. */
LockGuard::~LockGuard() {
   if (state_) {
      state_->Unlock();
   }
}

/** @brief Releases the mutex if owned.
 *
 * @note The lock must be acquired before calling this method, otherwise undefined behavior occurs.
 */
void
LockGuard::Unlock() {
   assert(state_);
   assert(state_ && state_->OwnsLock());
   if (!state_) {
      return;
   }

   state_->Unlock();
}

/** @brief Checks if the LockGuard currently owns the lock.
 *
 * @return True if the LockGuard owns the lock, false otherwise.
 */
bool
LockGuard::OwnsLock() const {
   return state_ && state_->OwnsLock();
}

/** @brief Acquires the mutex for the current coroutine.
 *
 * @return A promise that resolves once the mutex is acquired.
 */
WPromise<void>
LockGuard::Lock() {
   assert(state_);
   if (!state_) {
      return WPromise<void>::Reject<Exception>("LockGuard has no mutex");
   }

   return state_->Lock();
}

}  // namespace promise
