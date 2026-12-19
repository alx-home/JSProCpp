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

#include "core.h"

#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>

class CVPromise;

namespace promise {

/**
 * @brief Coroutine-friendly mutual exclusion primitive for async synchronization.
 *
 * Mutex allows coroutines to synchronize access to shared resources through async mutual exclusion.
 * - Lock() acquires the mutex for the current coroutine.
 * - operator*() provides awaitable handles for coroutines.
 *
 * Usage:
 *   - co_await Lock() or co_await *mutex to await the lock.
 *   - UnLock() to release the mutex.
 *   - OwnsLock() to check if the mutex is currently owned.
 */
class Mutex {
public:
   /**
    * @brief Constructs a new Mutex with a fresh lock state.
    */
   Mutex() = default;

   Mutex(Mutex const&)                = delete;
   Mutex(Mutex&&) noexcept            = delete;
   Mutex& operator=(Mutex const&)     = delete;
   Mutex& operator=(Mutex&&) noexcept = delete;

   /**
    * @brief Destroys the mutex.
    */
   virtual ~Mutex() = default;

   /**
    * @brief Gets the underlying WPromise<void> for direct inspection or co_await.
    */
   [[nodiscard]] WPromise<void> operator*();

   /**
    * @brief Acquires the mutex for the current coroutine.
    */
   [[nodiscard]] WPromise<void> Lock();

   /**
    * @brief Releases the mutex, allowing other waiters to acquire it.
    */
   void UnLock();

   /**
    * @brief Checks if the mutex is currently owned (locked).
    */
   bool OwnsLock() const;

private:
   /** @brief Lifecycle of one queued acquisition request. */
   struct Waiter {
      enum class State {
         WAITING,   /**< Queued and waiting for ownership. */
         GRANTED,   /**< Ownership was handed over; the resolve handle was taken. */
         CANCELLED, /**< Handle dropped while still queued. */
         RELEASED,  /**< Handle dropped after ownership was handed over. */
      };

      std::shared_ptr<Resolve<void>> resolve_{};
      std::shared_ptr<Reject>        reject_{};
      State                          state_{State::WAITING};
   };

   /**
    * @brief Hand ownership to the next live waiter, if any.
    *
    * @param next Receives the resolve handle of the waiter that was granted ownership.
    *
    * @return True when a waiter was granted ownership; false when the mutex became free.
    *
    * @note Must be called with `mutex_` held; the caller invokes @p next after unlocking.
    */
   [[nodiscard]] bool HandOffLocked(std::shared_ptr<Resolve<void>>& next) noexcept;

   /**
    * @brief Cancel a queued acquisition whose returned handle was dropped.
    *
    * @param waiter Waiter whose promise handle was abandoned.
    *
    * @note If ownership was already handed over, it is released again and passed to the next
    *       waiter: nobody is left to call UnLock().
    */
   void CancelWaiter(std::shared_ptr<Waiter> const& waiter) noexcept;

   /** @brief Mutex for synchronizing access to the lock state. */
   mutable std::mutex mutex_;
   /** @brief Whether the mutex is currently owned. */
   bool owned_{false};
   /** @brief FIFO queue of acquisition requests waiting for ownership. */
   std::deque<std::shared_ptr<Waiter>> waiters_{};
};

/**
 * @brief RAII-style guard for managing Mutex locks.
 *
 * LockGuard releases a lock upon destruction.
 * It supports move semantics but not copy semantics.
 *
 * @note The lock is not acquired upon construction; call co_await lock.Lock() to acquire the mutex.
 */
class LockGuard {
public:
   /**
    * @brief Non-throwing callback used to release a mutex.
    */
   using UnlockCallback = std::move_only_function<void(Mutex&) noexcept>;

   /** @brief Constructs a LockGuard associated with a Mutex without acquiring the lock.
    *
    * @param mutex The mutex to associate with this guard.
    * @param unlock Non-throwing callback used by Unlock() and the destructor to release the
    * mutex. This callback can implement a custom release strategy, for example by dispatching the
    * unlock operation to another thread.
    *
    * @note This callback must not throw. The non-throwing requirement is encoded by the callback
    * type.
    */
   LockGuard(Mutex& mutex, UnlockCallback unlock = {});

   /** @brief Creates a LockGuard and acquires the mutex.
    *
    * @param mutex The mutex to lock.
    * @param defer_lock - If true, the LockGuard will be created without acquiring the lock. The
    *                         caller must call Lock() to acquire the mutex.
    *                   - If false (default), the LockGuard will acquire the lock upon creation.
    * @param unlock Non-throwing callback used to release the mutex.
    * @return A promise that resolves to the created LockGuard once the mutex is acquired.
    */
   static WPromise<LockGuard>
   Create(Mutex& mutex, bool defer_lock = false, UnlockCallback unlock = {});

   LockGuard(LockGuard const&)            = delete;
   LockGuard& operator=(LockGuard const&) = delete;

   /** @brief Move constructor for LockGuard.
    * @param right The LockGuard to move from.
    *
    * @note If this LockGuard currently owns the lock, it will be released before acquiring the new
    * lock. After the move, the source LockGuard will no longer own any lock.
    */
   LockGuard(LockGuard&&) noexcept;
   /** @brief Move assignment operator for LockGuard.
    * @param right The LockGuard to move from.
    *
    * @return A reference to this LockGuard after the move.
    *
    * @note If this LockGuard currently owns the lock, it will be released before acquiring the new
    * lock. After the move, the source LockGuard will no longer own any lock.
    */
   LockGuard& operator=(LockGuard&&) noexcept;

   /** @brief Destroys the LockGuard, releasing the mutex if owned. */
   virtual ~LockGuard();

   /** @brief Acquires the mutex for the current coroutine.
    *
    * @return A promise that resolves once the mutex is acquired.
    */
   [[nodiscard]] WPromise<void> Lock();

   /** @brief Releases the mutex if owned.
    *
    * @note The lock must be acquired before calling this method, otherwise undefined behavior
    * occurs.
    */
   void Unlock();

   /** @brief Checks if the LockGuard currently owns the lock.
    *
    * @return True if the LockGuard owns the lock, false otherwise.
    */
   bool OwnsLock() const;

private:
   /**
    * @brief Shared ownership state.
    *
    * Coroutines started by `Lock()` (and by `CVPromise::Wait(LockGuard&)`) keep this state alive
    * through a `shared_ptr`, so they never dereference a destroyed `LockGuard`. If the guard is
    * gone by the time ownership is acquired, the last reference releases the lock again.
    */
   struct State : std::enable_shared_from_this<State> {
      Mutex*            mutex_{nullptr};
      UnlockCallback    unlock_{};
      std::atomic<bool> owned_{false};

      State(Mutex& mutex, UnlockCallback unlock);
      ~State();

      State(State const&)            = delete;
      State& operator=(State const&) = delete;

      /** @brief Acquires the mutex and marks this state as its owner. */
      [[nodiscard]] WPromise<void> Lock();

      /** @brief Releases the mutex if this state currently owns it. */
      void Unlock() noexcept;

      /** @brief Whether this state currently owns the mutex. */
      [[nodiscard]] bool OwnsLock() const noexcept;
   };

   /** @brief Guard state, null only for a moved-from guard. */
   std::shared_ptr<State> state_{};

   friend class ::CVPromise;
};
}  // namespace promise
