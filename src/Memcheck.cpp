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

#include "core/Memcheck.h"

#include "Log.h"

#include <atomic>
#include <cassert>
#include <mutex>
#include <sstream>
#include <unordered_set>

namespace promise {

#ifdef JSPROCPP_MEMCHECK

namespace details {
std::atomic<MemcheckRegistry*> active_registry{nullptr};
}  // namespace details

/**
 * @brief Construct a Refcount for a promise pointer.
 *
 * @param ptr Pointer to the promise being tracked.
 * @throws std::bad_alloc When registering the promise pointer fails.
 * @throws std::system_error When locking the tracking registry fails.
 */
Refcount::Refcount([[maybe_unused]] VPromise* ptr) noexcept(false) {
   if (details::MemcheckRegistry* const registry = details::active_registry.load()) {
#   ifdef JSPROCPP_MEMCHECK_FULL
      {
         std::scoped_lock lock{registry->mutex_};
         registry->ptrs_.emplace(ptr);
      }
      ptr_ = ptr;
#   endif

      registry_ = registry;
      ++registry->counter_;
   }
}

/**
 * @brief Destructor that decrements the counter and removes the pointer from
 * tracking.
 */
Refcount::~Refcount() noexcept {
   if (registry_ != nullptr && details::active_registry.load() == registry_) {
#   ifdef JSPROCPP_MEMCHECK_FULL
      {
         std::scoped_lock lock{registry_->mutex_};
         registry_->ptrs_.erase(ptr_);
      }
#   endif

      --registry_->counter_;
   }
}

namespace mmchk {

Check::Check() noexcept { details::active_registry = &registry_; }

Check::~Check() noexcept(false) {
   details::active_registry = nullptr;

   auto const refcount = registry_.counter_.load();

   if (refcount) {
      std::ostringstream message{};
      message << "Promise: Leak memory detected (" << refcount << " unterminated promises)";
#   ifdef JSPROCPP_MEMCHECK_FULL
      for (auto const& ptr : registry_.ptrs_) {
         message << "\nAt addr: " << static_cast<void const*>(ptr);
      }
#   endif

      // Error level: fatal (asserts) with the default sink, so a leak cannot pass silently.
      Log(LogLevel::ERR, message.str());
      assert(false && "jsprocpp: promise leak detected");
   }
}

}  // namespace mmchk

/**
 * @brief Helper for memory leak detection in debug mode.
 * When enabled, this function returns a scope guard that checks for active
 * promises on destruction. If any active promises are detected, it reports the
 * number of leaks and their addresses.
 *
 * @note This should be used at the beginning of the main function to ensure it
 * runs for the entire program duration.
 *
 * @return Scope guard that checks for memory leaks on destruction.
 */
[[nodiscard]] mmchk::Check
Memcheck() noexcept {
   return mmchk::Check{};
}
#endif  // JSPROCPP_MEMCHECK

}  // namespace promise