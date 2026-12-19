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

#include "Log.h"

#include <atomic>
#include <cassert>
#include <iostream>
#include <utility>

namespace promise {
namespace {

/**
 * @brief Logger declared by the application, or nullptr when diagnostics are disabled.
 *
 * Non-owning and trivially destructible: the application owns the `promise::Logger` (declared in
 * `main()`), this pointer only forwards to it. Being constant-initialized and trivially
 * destructible, it stays valid during static destruction, so a promise destroyed at exit simply
 * finds nullptr and stays silent instead of touching a destroyed object. Nothing is allocated on
 * the heap and nothing leaks.
 */
std::atomic<Logger*> active_logger{nullptr};

}  // namespace

Logger::Logger() noexcept {
   Logger* expected = nullptr;

   [[maybe_unused]] auto const result{active_logger.compare_exchange_strong(expected, this)};
   assert(
     result && "promise::Logger constructed out of order (another logger was already installed)"
   );
}

Logger::~Logger() noexcept {
   Logger* expected = this;

   [[maybe_unused]] auto const result{active_logger.compare_exchange_strong(expected, nullptr)};
   assert(result && "promise::Logger destroyed out of order (another logger was installed)");
}

void
Logger::SetHandler(LogHandler handler) noexcept(false) {
   auto shared = handler ? std::make_shared<LogHandler>(std::move(handler)) : nullptr;

   std::scoped_lock lock{mutex_};
   handler_ = std::move(shared);
}

void
Logger::DefaultSink(LogLevel level, std::string_view message) noexcept(false) {
   if (level == LogLevel::ERR) {                             // GCOVR_EXCL_BR_LINE
      std::cerr << "[jsprocpp][error] " << message << '\n';  // GCOVR_EXCL_LINE

      // Error diagnostics report caller bugs (dropped handle, leaks, ...): fail loudly in debug
      // builds. Install a handler with promise::SetLogHandler() to take over the policy.
      assert(false && "jsprocpp: error diagnostic emitted (see the [jsprocpp][error] line)");
   } else {
      std::cerr << "[jsprocpp][info] " << message << '\n';
   }
}

void
Logger::Emit(LogLevel level, std::string_view message) noexcept {
   try {
      std::shared_ptr<LogHandler> handler{};
      {
         // The handler is copied out and invoked without holding the lock so that a handler which
         // logs (or reconfigures logging) cannot deadlock.
         std::scoped_lock lock{mutex_};
         handler = handler_;
      }

      if (handler) {
         (*handler)(level, message);
         return;
      }

      DefaultSink(level, message);
   } catch (...) {
      // Diagnostics must never escape a destructor.
   }
}

void
Log(LogLevel level, std::string_view message) noexcept {
   if (Logger* const logger = active_logger) {  // GCOVR_EXCL_BR_LINE
      logger->Emit(level, message);
   }
}

void
SetLogHandler(LogHandler handler) noexcept(false) {
   if (Logger* const logger = active_logger) {  // GCOVR_EXCL_BR_LINE
      logger->SetHandler(std::move(handler));
   }
}

}  // namespace promise
