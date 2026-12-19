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

#include "Log.h"
#include "core/WPromise.h"
#include "core/helpers.h"

/**
 * @brief Generic promise type: coroutine return type and owning handle.
 *
 * Use `Promise<T>` everywhere:
 * - as the return type of coroutine functions (`co_return`), resolver-driven or not,
 * - as the owning, awaitable handle returned by functions and helpers.
 *
 * The type never depends on the resolver mode. When `Promise<T>` is used as a coroutine return
 * type, the coroutine machinery selects the resolver-less or resolver-driven promise type from
 * the function parameters (`Resolve<T>` / `Reject` parameters select resolver-driven mode).
 *
 * @tparam T The value type that the promise resolves to (defaults to void).
 */
template <class T = void>
using Promise = promise::details::WPromise<T>;

#if defined(JSPROCPP_LEGACY_WPROMISE)
/**
 * @brief Legacy alias for the owning promise handle.
 *
 * Enabled with the `JSPROCPP_ENABLE_LEGACY_WPROMISE` CMake option to keep existing code using
 * `WPromise<T>` working. New code should use `Promise<T>`.
 *
 * @tparam T The value type that the promise resolves to (defaults to void).
 */
template <class T = void>
using WPromise = promise::details::WPromise<T>;
#endif

/**
 * @brief Public resolve handle alias.
 */
template <class T = void>
using Resolve = promise::Resolve<T>;
/**
 * @brief Public reject handle alias.
 *
 * @throws std::bad_alloc When allocating promises or results fails.
 * @throws std::exception Any exception propagated by the awaited promises or their callbacks.
 */
using Reject = promise::Reject;
