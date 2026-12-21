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

#include "core.h"

#include <cassert>
#include <exception>
#include <memory>
#include <optional>
#include <type_traits>
#include <utils/Scoped.h>
#include <variant>

namespace promise {

template <class T, bool WITH_RESOLVER>
class Handle;

template <class T>
class ValuePromise;

namespace details {

/**
 * @brief Single-allocation block holding a resolver and its resolve/reject handles.
 *
 * @tparam T Promise value type.
 */
template <class T>
struct ResolverBlock;

}  // namespace details

/**
 * @brief Helper template to store resolver values.
 *
 * @tparam T The value type to store.
 *
 * This template provides a way to store values of type T in a std::optional
 * to handle the case where T itself is optional.
 */
template <class T>
struct ResolverValue {
   // std::optional to handle std::optional<std::optional>...
   /** @brief Storage for the resolved value. */
   std::optional<T> value_{};
};

/**
 * @brief Specialization of ResolverValue for void types.
 *
 * For void types, we simply track whether a value has been set using a boolean
 * flag.
 */
template <>
struct ResolverValue<void> {
   /** @brief Flag indicating whether the void promise has been resolved. */
   bool value_is_set_{false};
};

/**
 * @brief Shared resolver state for Promise<T>.
 *
 * @tparam T Promise value type.
 */
template <class T>
class Resolver : private ResolverValue<T> {
public:
   /** @brief Weak reference to resolver-backed or direct promise state. */
   using Promise = std::
     variant<std::weak_ptr<details::Promise<T, true>>, std::weak_ptr<details::Promise<T, false>>>;

private:
   /** @brief Construct an empty resolver state. */
   Resolver() noexcept = default;

   /** @brief Grants the single-allocation resolver block access to the constructor. */
   template <class>
   friend struct details::ResolverBlock;

public:
   /** @brief Virtual destructor for shared resolver state. */
   virtual ~Resolver() noexcept = default;

   /**
    * @brief Create resolver state and its public resolve/reject handles.
    *
    * @return Tuple of resolver state, resolve handle, and reject handle.
    *
    * @throws std::bad_alloc When the resolver state or its handles cannot be allocated.
    */
   static constexpr std::
     tuple<std::shared_ptr<Resolver<T>>, std::shared_ptr<Resolve<T>>, std::shared_ptr<Reject>>
     Create() noexcept(false);

   /**
    * @brief Check if the resolver is already resolved.
    * @return True if already resolved, false otherwise.
    */
   [[nodiscard]] bool Done() const noexcept;

   /**
    * @brief Resolve the promise with a value.
    * @param value Value to resolve with.
    * @return True if this call resolved the promise, false if it was already
    * resolved.
    *
    * @throws std::exception Any exception thrown while constructing/storing the value, while
    *         locking the promise state (std::system_error), or propagated by resumed continuations
    *         (including std::bad_alloc).
    */
   template <class TT>
      requires(!std::is_void_v<T> && std::is_convertible_v<TT, T>)
   bool Resolve(TT&& value) noexcept(false);

   /**
    * @brief Resolve the promise with a value.
    * @return True if this call resolved the promise, false if it was already
    * resolved.
    *
    * @throws std::exception Any exception propagated by resumed continuations or std::system_error
    *         when locking the promise state fails.
    */
   template <class...>
      requires(std::is_void_v<T>)
   bool Resolve() noexcept(false);

   /**
    * @brief Reject the promise with an exception and a shared resolved flag.
    * @param exception Exception to store.
    * @param resolved Shared resolved flag.
    * @return True if this call rejected the promise, false if it was already
    * rejected.
    *
    * @throws std::exception Any exception thrown by the EXCEPTION constructor or propagated by
    *         resumed continuations; std::bad_alloc when capturing the exception fails.
    */
   template <class EXCEPTION, class... ARGS>
   bool Reject(ARGS&&... args) noexcept(false);

   /**
    * @brief Reject the promise with an exception and a shared resolved flag.
    * @param exception Exception to store.
    * @return True if this call rejected the promise, false if it was already
    * rejected.
    *
    * @throws std::exception Any exception propagated by resumed continuations; std::system_error
    *         when locking the promise state fails.
    */
   bool Reject(std::exception_ptr exception) noexcept(false);

private:
   Promise            promise_{std::weak_ptr<details::Promise<T, false>>{}};
   std::exception_ptr exception_{};
   /** @brief Set once a resolve/reject attempt has claimed the resolver. */
   std::atomic<bool> resolving_{false};
   /** @brief Set once the value or exception has been stored; lock-free completion state. */
   std::atomic<bool> resolved_{false};

   friend class details::Promise<T, true>;
   friend class promise::Handle<T, true>;
   friend class details::Promise<T, false>;
   friend class promise::Handle<T, false>;
   friend class promise::ValuePromise<T>;

   /** @brief Grants the enclosing Resolver<T> access to PromiseType's private members.
    *
    * @warning For testing purposes only - this is not intended for general use.
    */
   friend struct ::promise::Test;
};

}  // namespace promise
