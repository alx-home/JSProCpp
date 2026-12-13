// Keeps the public API free of collisions with Windows macros.
//
// <windows.h> defines a large number of unprefixed macros (ERROR, DELETE, min, max, ...). Because
// this translation unit includes it *before* the library headers, adding an identifier that a
// Windows header also defines breaks this build instead of breaking every consumer on Windows.

#if defined(_WIN32)
#   define NOMINMAX
#   define WIN32_LEAN_AND_MEAN
#   include <windows.h>
#endif

#include <promise/promise.h>

#include <type_traits>

// LogLevel must survive <windows.h>: wingdi.h defines `#define ERROR 0`.
static_assert(std::is_enum_v<promise::LogLevel>);
static_assert(promise::LogLevel::INFO != promise::LogLevel::ERR);

// The diagnostics API keeps working with the Windows macros in scope.
static_assert(std::is_invocable_v<decltype(&promise::Log), promise::LogLevel, std::string_view>);
static_assert(std::is_invocable_v<decltype(&promise::SetLogHandler), promise::LogHandler>);
