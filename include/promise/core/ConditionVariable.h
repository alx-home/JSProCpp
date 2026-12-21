/*
MIT License

Copyright (c) 2026 Alexandre GARCIN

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

#include <atomic>
#include <cstdint>

namespace promise {

/**
 * @brief Lightweight condition variable for promises.
 *
 * `std::condition_variable_any` allocates internal state on construction on MSVC, which would add
 * a heap allocation to every promise. This equivalent uses a C++20 atomic wait instead: it is
 * allocation-free and only a few bytes large. It supports the same `wait(lock, pred)` /
 * `notify_all()` contract used by the promise state.
 */
class ConditionVariable {
public:
   /** @brief Construct a condition variable with no waiters. */
   ConditionVariable() noexcept = default;

   /** @brief Condition variables are not copyable. */
   ConditionVariable(ConditionVariable const&) noexcept = delete;
   /** @brief Condition variables are not assignable. */
   ConditionVariable& operator=(ConditionVariable const&) noexcept = delete;

   /** @brief Wake all threads currently waiting on this condition variable. */
   void notify_all() noexcept {
      epoch_.fetch_add(1);
      epoch_.notify_all();
   }

   /**
    * @brief Wait until @p pred returns true.
    *
    * @param lock Lock protecting the condition state; released while waiting and reacquired
    * before returning (or before re-evaluating the predicate).
    * @param pred Condition to wait for.
    */
   template <class LOCK, class PRED>
   void wait(LOCK& lock, PRED pred) noexcept(false) {
      for (;;) {
         if (pred()) {
            return;
         }

         auto const epoch = epoch_.load();
         lock.unlock();
         epoch_.wait(epoch);
         lock.lock();
      }
   }

private:
   /** @brief Generation counter bumped by every notify_all(). */
   std::atomic<std::uint64_t> epoch_{0};
};

}  // namespace promise
