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

#include "VPromise.h"

#include <atomic>
#include <cstddef>
#include <mutex>
#include <unordered_set>

namespace promise {

#ifdef JSPROCPP_MEMCHECK
namespace details {
/**
 * @brief State of the promise tracking.
 *
 * Owned by `promise::Memcheck()`: the registry lives exactly as long as the guard returned by that
 * function, so it is neither allocated on the heap nor leaked, and promises created without a guard
 * are simply not tracked.
 */
struct MemcheckRegistry {
   /** @brief Number of promises currently alive. */
   std::atomic<std::size_t> counter_{};

#   ifdef JSPROCPP_MEMCHECK_FULL
   /** @brief Set of active promise pointers for detailed leak reporting. */
   std::unordered_set<VPromise const*> ptrs_{};
   /** @brief Guards `ptrs_`. */
   std::mutex mutex_{};
#   endif
};

/**
 * @brief Registry installed by `promise::Memcheck()`, or nullptr when tracking is disabled.
 *
 * Non-owning and trivially destructible, so a promise destroyed during static destruction finds
 * nullptr and stops tracking instead of touching a destroyed registry.
 */
extern std::atomic<MemcheckRegistry*> active_registry;
}  // namespace details

/**
 * @brief Helper for memory leak detection in debug mode.
 *
 * When enabled, this class tracks the number of active promises and reports leaks when the
 * registry that owns it is destroyed.
 */
struct Refcount {
   /** @brief Registry this instance registered with, or null when tracking was inactive. */
   details::MemcheckRegistry* registry_{nullptr};

#   ifdef JSPROCPP_MEMCHECK_FULL
   VPromise* ptr_{nullptr};
#   endif

   /**
    * @brief Construct a Refcount for a promise pointer.
    *
    * Does nothing when no registry is installed (`promise::Memcheck()` not called).
    *
    * @param ptr Pointer to the promise being tracked.
    *
    * @throws std::bad_alloc When registering the promise pointer fails.
    * @throws std::system_error When locking the tracking registry fails.
    */
   explicit Refcount(VPromise* ptr) noexcept(false);

   Refcount(Refcount&&) noexcept                 = delete;
   Refcount(Refcount const&) noexcept            = delete;
   Refcount& operator=(Refcount&&) noexcept      = delete;
   Refcount& operator=(Refcount const&) noexcept = delete;

   /**
    * @brief Destructor that decrements the counter and removes the pointer from tracking.
    */
   ~Refcount() noexcept;
};
#endif  // JSPROCPP_MEMCHECK

#ifdef JSPROCPP_MEMCHECK
namespace mmchk {
/**
 * @brief Leak-detection guard owning the tracking registry and reporting leaked promises.
 *
 * Declare one instance at the top of `main()` (or use `promise::Memcheck()`) to enable tracking for
 * the whole program lifetime.
 */
class Check {
public:
   /** @brief Install this guard's registry and start tracking promises. */
   Check() noexcept;

   /**
    * @brief Uninstall the registry and report promises that were never destroyed.
    *
    * @throws std::bad_alloc When formatting the leak report fails.
    */
   ~Check() noexcept(false);

   Check(Check&&) noexcept                 = delete;
   Check(Check const&) noexcept            = delete;
   Check& operator=(Check&&) noexcept      = delete;
   Check& operator=(Check const&) noexcept = delete;

private:
   /** @brief Registry installed while this guard is alive. */
   details::MemcheckRegistry registry_{};
};
}  // namespace mmchk

/**
 * @brief Helper for memory leak detection in debug mode.
 * When enabled, this function returns a scope guard that checks for active promises on destruction.
 * If any active promises are detected, it reports the number of leaks and their addresses.
 *
 * @note This should be used at the beginning of the main function to ensure it runs for the entire
 * program duration.
 *
 * @return Scope guard that checks for memory leaks on destruction.
 */
[[nodiscard]] mmchk::Check Memcheck() noexcept;
#endif  // JSPROCPP_MEMCHECK

}  // namespace promise