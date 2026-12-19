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

#include <cassert>
#include <memory>
#include <type_traits>
#include <concepts>

namespace promise {

template <class T>
class Resolver;

/**
 * @brief Resolver handle used to resolve a promise with a value.
 */
template <class T = void>
class Resolve;

/**
 * @brief Resolver for Promise<void>.
 */
template <>
class Resolve<void> : public std::enable_shared_from_this<Resolve<void>> {
private:
   /**
    * @brief Construct a void resolver from an implementation callback.
    *
    * @param resolver Shared resolver state.
    */
   Resolve(std::shared_ptr<Resolver<void>> resolver) noexcept;

public:
   /**
    * @brief Resolved value type exposed for type traits.
    */
   using TYPE = void;

   /**
    * @brief Create a shared resolve handle for Promise<void>.
    *
    * @param resolver Shared resolver state.
    *
    * @return Shared resolve handle.
    *
    * @throws std::bad_alloc When the handle cannot be allocated.
    */
   static std::shared_ptr<Resolve<void>> Create(std::shared_ptr<Resolver<void>> resolver) noexcept(
     false
   );

   /**
    * @brief Resolve the promise.
    *
    * @return True if this call resolved the promise, false if it was already resolved.
    *
    * @throws std::exception Any exception propagated by the resolved continuation or resumed
    *         coroutine (or std::bad_alloc while allocating internal state).
    */
   bool operator()() const noexcept(false);

   /**
    * @brief Check whether this resolver has already resolved.
    *
    * @return True if this resolver has already resolved, false if it can still resolve.
    */
   operator bool() const noexcept;

private:
   std::shared_ptr<Resolver<void>> resolver_;
};

/**
 * @brief Resolver for Promise<T>.
 */
template <class T>
   requires(!std::is_void_v<T>)
class Resolve<T> : public std::enable_shared_from_this<Resolve<T>> {
private:
   /**
    * @brief Construct a value resolver from an implementation callback.
    *
    * @param resolver Shared resolver state.
    */
   Resolve(std::shared_ptr<Resolver<T>> resolver) noexcept;

public:
   /**
    * @brief Resolved value type exposed for type traits.
    */
   using TYPE = T;

   /**
    * @brief Create a shared resolve handle for Promise<T>.
    *
    * @param resolver Shared resolver state.
    *
    * @return Shared resolve handle.
    *
    * @throws std::bad_alloc When the handle cannot be allocated.
    */
   static std::shared_ptr<Resolve<T>> Create(std::shared_ptr<Resolver<T>> resolver) noexcept(false);

   /**
    * @brief Resolve the promise with a value.
    *
    * @param value Value to resolve with.
    *
    * @return True if this call resolved the promise, false if it was already resolved.
    *
    * @throws std::exception Any exception thrown while converting/storing the value or propagated
    *         by resumed continuations (including std::bad_alloc).
    */
   template <class T2>
      requires(std::convertible_to<T2, T>)
   bool operator()(T2&& value) const noexcept(false);

   /**
    * @brief Check whether this resolver has already resolved.
    *
    * @return True if this resolver has already resolved, false if it can still resolve.
    */
   operator bool() const noexcept;

private:
   std::shared_ptr<Resolver<T>> resolver_;
};

}  // namespace promise
