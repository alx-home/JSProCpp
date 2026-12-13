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
 * @brief Emit a library diagnostic.
 *
 * @param level Severity of the message.
 * @param message Message to emit.
 *
 * @note Never throws, and safe to call from destructors. When no handler is installed, the default
 *       sink writes `[jsprocpp][info]` / `[jsprocpp][error]` prefixed lines to `std::cerr` and, for
 *       error-level messages, executes `assert(false && ...)` so a caller bug cannot pass silently
 *       in debug builds.
 */
void Log(LogLevel level, std::string_view message) noexcept;

/**
 * @brief Install the handler used for library diagnostics.
 *
 * Passing an empty handler restores the default sink described in Log().
 *
 * @param handler Handler to install, or an empty handler to restore the default.
 *
 * @note Thread-safe: may be called concurrently with diagnostics being emitted.
 */
void SetLogHandler(LogHandler handler);

namespace details {
/** @brief Emit an error-level diagnostic. */
inline void
LogError(std::string_view message) noexcept {
   Log(LogLevel::ERR, message);
}
}  // namespace details

}  // namespace promise
