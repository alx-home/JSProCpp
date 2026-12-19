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
#include <memory>
#include <functional>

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
   return [this] -> Promise<void> {
      auto [promise, resolve, reject] = WPromise<void>::Create();
      (void)reject;

      std::unique_lock lock{mutex_};
      auto             current_promise = promise_;
      promise_                         = std::move(promise);
      lock.unlock();

      co_await current_promise;

      lock.lock();
      assert(!resolve_);
      resolve_ = std::move(resolve);
   };
}

/**
 * @brief Releases the mutex, allowing other waiters to acquire it.
 */
void
Mutex::UnLock() {
   std::unique_lock lock{mutex_};
   assert(resolve_);
   auto resolve = std::move(resolve_);
   resolve_     = nullptr;

   lock.unlock();
   (*resolve)();
}

/**
 * @brief Checks if the mutex is currently owned (locked).
 */
bool
Mutex::OwnsLock() const {
   std::shared_lock lock{mutex_};
   return resolve_ != nullptr;
}

/** @brief Constructs a LockGuard associated with a Mutex without acquiring the lock.
 *
 * @param mutex The mutex to associate with this guard.
 * @param unlock Non-throwing callback used by Unlock() and the destructor to release the mutex.
 * This callback can implement a custom release strategy, for example by dispatching the unlock
 * operation to another thread.
 */
LockGuard::LockGuard(Mutex& mutex, UnlockCallback unlock)
   : mutex_(&mutex)
   , unlock_(std::move(unlock)) {}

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
   : own_lock_(right.own_lock_.load())
   , mutex_(right.mutex_)
   , unlock_(std::move(right.unlock_)) {
   right.own_lock_ = false;
   right.mutex_    = nullptr;
   right.unlock_   = nullptr;
}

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
      if (own_lock_) {
         assert(mutex_);
         if (unlock_) {
            unlock_(*mutex_);
         } else {
            mutex_->UnLock();
         }
      }

      own_lock_       = right.own_lock_.load();
      mutex_          = right.mutex_;
      unlock_         = std::move(right.unlock_);
      right.own_lock_ = false;
      right.mutex_    = nullptr;
      right.unlock_   = nullptr;
   }

   return *this;
}

/** @brief Destroys the LockGuard, releasing the mutex if owned. */
LockGuard::~LockGuard() {
   if (own_lock_) {
      assert(mutex_);

      if (unlock_) {
         unlock_(*mutex_);
      } else {
         mutex_->UnLock();
      }
   }
}

/** @brief Releases the mutex if owned.
 *
 * @note The lock must be acquired before calling this method, otherwise undefined behavior occurs.
 */
void
LockGuard::Unlock() {
   assert(own_lock_);
   assert(mutex_);
   own_lock_ = false;

   if (unlock_) {
      unlock_(*mutex_);
   } else {
      mutex_->UnLock();
   }
}

/** @brief Checks if the LockGuard currently owns the lock.
 *
 * @return True if the LockGuard owns the lock, false otherwise.
 */
bool
LockGuard::OwnsLock() const {
   return own_lock_;
}

/** @brief Acquires the mutex for the current coroutine.
 *
 * @return A promise that resolves once the mutex is acquired.
 */
WPromise<void>
LockGuard::Lock() {
   assert(mutex_);
   assert(!own_lock_);
   return [this]() -> Promise<void> {
      co_await mutex_->Lock();

      [[maybe_unused]] bool was_owned = own_lock_.exchange(true);
      assert(!was_owned && "LockGuard already owns the lock");
   };
}

}  // namespace promise
