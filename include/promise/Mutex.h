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

#include <functional>
#include <memory>

class CVPromise;

namespace promise {

namespace detail {
/** @brief Shared mutex/waiter queue state; defined in Mutex.cpp. */
struct MutexState;
/** @brief Shared LockGuard ownership state; defined in Mutex.cpp. */
struct LockGuardState;
}  // namespace detail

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
 *
 * Lifetime: the lock state is reference-counted internally and shared with queued waiters and with
 * LockGuard ownership states, so destroying the Mutex while waiters are queued rejects them
 * instead of leaving them pending. A LockGuard may outlive its Mutex when no custom unlock callback
 * is used; custom callbacks receive a `Mutex&` and therefore require the Mutex to outlive them.
 */
class Mutex {
public:
   /** @brief Constructs a new Mutex with a fresh lock state. */
   Mutex();

   Mutex(Mutex const&)                = delete;
   Mutex(Mutex&&) noexcept            = delete;
   Mutex& operator=(Mutex const&)     = delete;
   Mutex& operator=(Mutex&&) noexcept = delete;

   /**
    * @brief Destroys the mutex and rejects every acquisition still queued behind it.
    *
    * Waiters that were already granted ownership keep the shared lock state alive so their owner
    * can still release it through a LockGuard.
    */
   virtual ~Mutex();

   /**
    * @brief Gets the underlying Promise<void> for direct inspection or co_await.
    */
   [[nodiscard]] Promise<void> operator*();

   /**
    * @brief Acquires the mutex for the current coroutine.
    *
    * The returned promise can be cancelled by dropping its last handle while it is still queued
    * (it is then rejected with `promise::Exception`); once ownership has been granted the
    * acquisition is complete and cancelling it turns the caller into the owner like any other
    * resolved acquisition.
    */
   [[nodiscard]] Promise<void> Lock();

   /**
    * @brief Releases the mutex, allowing other waiters to acquire it.
    */
   void UnLock();

   /**
    * @brief Checks if the mutex is currently owned (locked).
    */
   bool OwnsLock() const;

private:
   friend struct detail::LockGuardState;

   /** @brief Shared lock state, also kept alive by waiters and guard states. */
   std::shared_ptr<detail::MutexState> state_{};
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
    * type. A custom callback receives a `Mutex&`, so the Mutex must outlive the guard state that
    * may invoke it.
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
    *         Dropping the returned promise before it completes cancels the pending acquisition.
    */
   static Promise<LockGuard>
   Create(Mutex& mutex, bool defer_lock = false, UnlockCallback unlock = {});

   LockGuard(LockGuard const&)            = delete;
   LockGuard& operator=(LockGuard const&) = delete;

   /** @brief Move constructor.
    * @param right The LockGuard to move from.
    *
    * @note Ownership and any pending acquisition are transferred; after the move, the source
    * LockGuard no longer owns or references any lock.
    */
   LockGuard(LockGuard&&) noexcept;
   /** @brief Move assignment operator.
    * @param right The LockGuard to move from.
    *
    * @return A reference to this LockGuard after the move.
    *
    * @note If this LockGuard currently owns the lock, it is released first. After the move, the
    * source LockGuard no longer owns or references any lock.
    */
   LockGuard& operator=(LockGuard&&) noexcept;

   /** @brief Destroys the LockGuard, releasing the mutex if owned. */
   virtual ~LockGuard();

   /** @brief Acquires the mutex for the current coroutine.
    *
    * A guard owns the lock at most once at a time and can only have one acquisition in flight:
    * calling Lock() while this guard already owns the lock, or while a previous Lock() on the
    * same guard is still queued, returns a rejected promise with `promise::Exception`.
    *
    * @return A promise that resolves once the mutex is acquired. Dropping the last handle of this
    *         promise while the acquisition is still queued cancels the request and rejects the
    *         promise with `promise::Exception`.
    */
   [[nodiscard]] Promise<void> Lock();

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
   friend class ::CVPromise;

   /**
    * @brief Releases ownership (if held) and reacquires it once @p wait completes.
    *
    * Used by CVPromise::Wait(LockGuard&). The returned promise supports cancellation of the
    * pending reacquisition.
    */
   [[nodiscard]] Promise<void> ReacquireAfter(Promise<void> wait);

   /** @brief Shared guard state, null only for a moved-from guard. */
   std::shared_ptr<detail::LockGuardState> state_{};
};
}  // namespace promise
