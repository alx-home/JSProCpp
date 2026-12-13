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

#include "Log.h"

#include <cassert>
#include <iostream>
#include <memory>
#include <mutex>
#include <utility>

namespace promise {
namespace {

/**
 * @brief Singleton owning the installed diagnostic handler.
 *
 * The instance is shared through std::shared_ptr only: no raw owning pointer is stored and nothing
 * is leaked. Callers copy the shared_ptr for the duration of a single call, so a concurrent
 * SetLogHandler() cannot invalidate an in-flight handler.
 */
class Logger {
protected:
   Logger() = default;

public:
   /** @brief Get the process-wide logger instance. */
   [[nodiscard]] static std::shared_ptr<Logger> Instance() {
      struct MakeSharedEnabler final : Logger {};

      static auto const INSTANCE{std::make_shared<MakeSharedEnabler>()};
      return INSTANCE;
   }

   Logger(Logger const&)            = delete;
   Logger& operator=(Logger const&) = delete;
   Logger(Logger&&)                 = delete;
   Logger& operator=(Logger&&)      = delete;

   /** @brief Replace the handler; an empty handler restores the default sink. */
   void SetHandler(LogHandler handler) {
      auto shared = handler ? std::make_shared<LogHandler>(std::move(handler)) : nullptr;

      std::scoped_lock lock{mutex_};
      handler_ = std::move(shared);
   }

   /** @brief Emit a diagnostic through the installed handler, or the default sink. */
   void Emit(LogLevel level, std::string_view message) noexcept {
      try {
         std::shared_ptr<LogHandler> handler{};
         {
            // The handler is copied out and invoked without holding the lock so that a handler
            // which logs (or reconfigures logging) cannot deadlock.
            std::scoped_lock lock{mutex_};
            handler = handler_;
         }

         if (handler && *handler) {
            (*handler)(level, message);
            return;
         }

         DefaultSink(level, message);
      } catch (...) {
         // Diagnostics must never escape a destructor.
      }
   }

private:
   /**
    * @brief Default sink: prefix-tagged stderr, plus a debug assertion for error-level messages.
    */
   static void DefaultSink(LogLevel level, std::string_view message) {
      if (level == LogLevel::ERR) {
         std::cerr << "[jsprocpp][error] " << message << '\n';

         // Error diagnostics report caller bugs (dropped handle, leaks, ...): fail loudly in debug
         // builds. Install a handler with promise::SetLogHandler() to take over the policy.
         assert(false && "jsprocpp: error diagnostic emitted (see the [jsprocpp][error] line)");
      } else {
         std::cerr << "[jsprocpp][info] " << message << '\n';
      }
   }

   mutable std::mutex          mutex_{};
   std::shared_ptr<LogHandler> handler_{};
};

}  // namespace

void
Log(LogLevel level, std::string_view message) noexcept {
   Logger::Instance()->Emit(level, message);
}

void
SetLogHandler(LogHandler handler) {
   Logger::Instance()->SetHandler(std::move(handler));
}

}  // namespace promise
