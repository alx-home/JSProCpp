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

#include "concepts.inl"

#include <cassert>
#include <memory>

namespace promise {
class Reject;
}

/**
 * @brief Build a Promise from a std::move_only_function.
 *
 * @tparam FUN Function type (std::move_only_function).
 *
 * @param func Callable that returns Promise<T>.
 * @param args Arguments forwarded to the callable.
 *
 * @return Constructed promise.
 * @throws std::bad_alloc When allocating the promise state, callable, or handles fails.
 * @throws std::exception Any exception thrown by the callable or its arguments.
 */
template <class FUN, class... ARGS>
   requires(promise::IS_FUNCTION<FUN> && promise::IS_PROMISE_FUNCTION<FUN>)
[[nodiscard("Either store this promise or call Detach()")]] constexpr auto
MakePromise(FUN&& func, ARGS&&... args) noexcept(false);

/**
 * @brief Build a Create Promise from a std::move_only_function.
 *
 * @param func Callable returning a Promise or value.
 * @param args Arguments forwarded to the callable.
 *
 * @return Constructed promise.
 * @throws std::bad_alloc When allocating the promise state, callable, or handles fails.
 * @throws std::exception Any exception thrown by the callable or its arguments.
 */
template <class FUN, class... ARGS>
   requires(promise::IS_FUNCTION<FUN> && !promise::IS_PROMISE_FUNCTION<FUN>)
[[nodiscard("Either store this promise or call Detach()")]] constexpr auto
MakePromise(FUN&& func, ARGS&&... args) noexcept(false);

/**
 * @brief Build a Promise from a generic callable.
 *
 * @tparam FUN Callable type.
 *
 * @param func Callable that returns Promise<T> or T.
 * @param args Arguments forwarded to the callable.
 *
 * @return Constructed promise.
 * @throws std::bad_alloc When allocating the promise state, callable, or handles fails.
 * @throws std::exception Any exception thrown by the callable or its arguments.
 */
template <class FUN, class... ARGS>
   requires(!promise::IS_FUNCTION<FUN> && promise::weak_function_constructible<FUN>)
[[nodiscard("Either store this promise or call Detach()")]] constexpr auto
MakePromise(FUN&& func, ARGS&&... args) noexcept(false);

/**
 * @brief Build a resolver-style Promise from a std::move_only_function.
 *
 * @tparam FUN Function type (std::move_only_function).
 * @param func Callable that returns Promise<T, true>.
 *
 * @param args Arguments forwarded to the callable (after resolver args).
 *
 * @return Constructed resolver-style promise.
 * @throws std::bad_alloc When allocating the promise state, callable, or handles fails.
 * @throws std::exception Any exception thrown by the callable or its arguments.
 */
template <class FUN, class... ARGS>
   requires(promise::IS_FUNCTION<FUN>)
[[nodiscard]] constexpr auto MakeRPromise(FUN&& func, ARGS&&... args) noexcept(false);

/**
 * @brief Build a resolver-style Promise from a generic callable.
 *
 * @tparam FUN Callable type.
 *
 * @param func Callable that returns Promise<T, true>.
 * @param args Arguments forwarded to the callable (after resolver args).
 *
 * @return Constructed resolver-style promise.
 * @throws std::bad_alloc When allocating the promise state, callable, or handles fails.
 * @throws std::exception Any exception thrown by the callable or its arguments.
 */
template <class FUN, class... ARGS>
   requires(
     !promise::IS_FUNCTION<FUN> && promise::weak_function_constructible<FUN>
     && promise::WITH_RESOLVER<FUN>
   )
[[nodiscard]] constexpr auto MakeRPromise(FUN&& func, ARGS&&... args) noexcept(false);

/**
 * @brief Reject a promise with a constructed exception.
 *
 * @tparam EXCEPTION Exception type to construct.
 * @tparam RELAXED When true, ignore double-rejects.
 *
 * @param reject Reject handle.
 * @param args Constructor args for EXCEPTION.
 *
 * @return True if rejected, false if already rejected.
 *
 * @warning When RELAXED is false, a double reject throws.
 * @throws std::bad_alloc When constructing or capturing the exception fails.
 * @throws std::exception Any exception thrown by the EXCEPTION constructor or propagated by the
 * reject callback.
 * @throws promise::Exception When RELAXED is false and the promise was already rejected.
 */
template <class EXCEPTION, bool RELAXED = true, class... ARGS>
bool MakeReject(promise::Reject const& reject, ARGS&&... args) noexcept(false);

namespace promise {
/**
 * @brief Create a Create promise and its resolver.
 *
 * @tparam T Promise value type.
 *
 * @return Tuple of (promise, resolve handle, reject handle).
 * @throws std::bad_alloc When allocating the promise state or handles fails.
 */
template <class T>
constexpr std::tuple<details::WPromise<T>, std::shared_ptr<Resolve<T>>, std::shared_ptr<Reject>>
Create() noexcept(false);
}  // namespace promise
