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

#include <functional>
#include <memory>
#include <mutex>
#include <string_view>

namespace promise {

/**
 * @brief Severity attached to every library diagnostic.
 *
 * @note The error level is named `ERR`, not `ERROR`: `<wingdi.h>` (included by `<windows.h>`)
 *       contains `#define ERROR 0`, so an `ERROR` enumerator would be macro-replaced and fail to
 *       compile on Windows. `ERR` is only defined as a function-like macro by `minidrv.h`, which a
 *       leading `(` is required to expand, so it is safe as an identifier.
 *       `test/WindowsMacroSafety.cpp` compiles the public headers after `<windows.h>` to keep it
 *       that way.
 */
enum class LogLevel {
   /** @brief Informational message, always non-fatal. */
   INFO,
   /**
    * @brief Contract violation or caller bug (dropped promise handle, detected leak, ...).
    *
    * The default sink asserts in debug builds, so an error diagnostic is fatal unless a handler is
    * installed with SetLogHandler().
    */
   ERR,
};

/**
 * @brief Callback receiving diagnostics emitted by the library.
 *
 * @param level Severity of the message.
 * @param message Human-readable, already formatted message (no trailing newline).
 *
 * @note Implementations must not throw; exceptions escaping the handler are swallowed.
 */
using LogHandler = std::move_only_function<void(LogLevel level, std::string_view message)>;

/**
 * @brief Owner of the diagnostics state.
 *
 * Diagnostics are opt-in: declare one logger at the top of `main()` and every promise produces
 * them for the rest of the program.
 *
 * @code
 * int main() {
 *    promise::Logger logger;   // enables diagnostics
 *    ...
 * }
 * @endcode
 *
 * Without a logger, `Log()` and `SetLogHandler()` do nothing. That keeps the library free of any
 * global object with a destructor: there is nothing to leak, nothing to construct before
 * `main()`, and no static-destruction-order hazard when promises outlive the logger.
 *
 * @note Declare it *before* any promise so leak reporting, which happens in the logger's
 *       destructor chain, still sees it.
 */
class Logger {
public:
   /** @brief Make this the active logger and install the default sink. */
   Logger() noexcept;

   /**
    * @brief Stop receiving diagnostics and destroy the logger.
    *
    * Diagnostics emitted afterwards - typically from promises destroyed during static
    * destruction - are dropped instead of touching a destroyed logger.
    */
   ~Logger() noexcept;

   Logger(Logger const&) noexcept            = delete;
   Logger(Logger&&) noexcept                 = delete;
   Logger& operator=(Logger const&) noexcept = delete;
   Logger& operator=(Logger&&) noexcept      = delete;

   /**
    * @brief Install the handler receiving diagnostics.
    *
    * Passing an empty handler restores the default sink described in Log().
    *
    * @param handler Handler to install.
    *
    * @note Thread-safe: may be called concurrently with diagnostics being emitted.
    *
    * @throws std::bad_alloc When the handler wrapper cannot be allocated.
    * @throws std::system_error When locking the logger fails.
    */
   void SetHandler(LogHandler handler) noexcept(false);

   /**
    * @brief Emit a diagnostic through this logger.
    *
    * @param level Severity of the message.
    * @param message Message to emit.
    */
   void Emit(LogLevel level, std::string_view message) noexcept;

private:
   /** @brief Default sink: prefix-tagged stderr, plus a debug assertion for error-level messages.
    *
    * @throws std::exception Any iostream exception thrown while writing to std::cerr.
    */
   static void DefaultSink(LogLevel level, std::string_view message) noexcept(false);

   mutable std::mutex          mutex_{};
   std::shared_ptr<LogHandler> handler_{};
};

/**
 * @brief Emit a library diagnostic.
 *
 * @param level Severity of the message.
 * @param message Message to emit.
 *
 * @note Does nothing when the application declared no `promise::Logger`. Never throws, and safe to
 *       call from destructors. With the default sink, error-level messages are written to
 *       `std::cerr` as `[jsprocpp][error] ...` and followed by `assert(false && ...)`, so a caller
 *       bug cannot pass silently in debug builds.
 */
void Log(LogLevel level, std::string_view message) noexcept;

/**
 * @brief Install the handler used for library diagnostics on the active logger.
 *
 * Passing an empty handler restores the default sink described in Log().
 *
 * @param handler Handler to install, or an empty handler to restore the default.
 *
 * @note Does nothing when the application declared no `promise::Logger`. Thread-safe.
 *
 * @throws std::bad_alloc When the handler wrapper cannot be allocated.
 * @throws std::system_error When locking the logger fails.
 */
void SetLogHandler(LogHandler handler) noexcept(false);

namespace details {
/** @brief Emit an error-level diagnostic. */
inline void
LogError(std::string_view message) noexcept {
   Log(LogLevel::ERR, message);
}
}  // namespace details

}  // namespace promise
