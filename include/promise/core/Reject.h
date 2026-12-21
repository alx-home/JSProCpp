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

#include "EnableSharedFromThis.h"

#include <atomic>
#include <cassert>
#include <exception>
#include <functional>
#include <memory>

namespace promise {

/** @brief Forward declaration of the resolver state owning a rejector handle. */
template <class T>
class Resolver;

namespace details {

/** @brief Forward declaration of the single-allocation resolver block. */
template <class T>
struct ResolverBlock;

}  // namespace details

/**
 * @brief Rejector handle used to reject a promise with an exception.
 */
class Reject : public EnableSharedFromThis<Reject> {
private:
   /**
    * @brief Construct a rejector from an implementation callback.
    *
    * @param impl Callback invoked on reject.
    */
   Reject(std::move_only_function<bool(std::exception_ptr)> impl) noexcept;

   /**
    * @brief Construct a rejector owned by a resolver (non-owning back-reference).
    *
    * @tparam T Promise value type of the owning resolver.
    *
    * @param resolver Resolver shared state.
    */
   template <class T>
   explicit Reject(Resolver<T>* resolver) noexcept;

public:
   /**
    * @brief Create a shared reject handle.
    *
    * @param impl Callback invoked when rejecting.
    *
    * @return Shared reject handle.
    *
    * @throws std::bad_alloc When the handle cannot be allocated.
    */
   static std::shared_ptr<Reject> Create(
     std::move_only_function<bool(std::exception_ptr)> impl
   ) noexcept(false);

   /** @brief Grants resolver state access to the owning-constructor. */
   template <class>
   friend class Resolver;

   /** @brief Grants the resolver block access to the owning-constructor. */
   template <class>
   friend struct details::ResolverBlock;

   /**
    * @brief Reject the promise with an exception.
    *
    * @param exception Exception to store.
    *
    * @return True if this call rejected the promise, false if it was already
    * rejected.
    *
    * @throws std::exception Any exception propagated by the stored reject callback.
    */
   bool operator()(std::exception_ptr exception) const noexcept(false);

   /**
    * @brief Reject the promise with an exception of type EXCEPTION.
    *
    * @tparam EXCEPTION Exception type to construct.
    *
    * @param exception Exception to store.
    *
    * @return True if this call rejected the promise, false if it was already
    * rejected.
    *
    * @throws std::bad_alloc When capturing the exception object fails.
    * @throws std::exception Any exception propagated by the stored reject callback.
    */
   template <class EXCEPTION>
   bool operator()(EXCEPTION&& exception) const noexcept(false);

   /**
    * @brief Reject the promise with an exception of type EXCEPTION constructed
    * with ARGS.
    *
    * @tparam EXCEPTION Exception type to construct.
    * @tparam ARGS Constructor arguments for the exception.
    *
    * @param args Arguments forwarded to the exception constructor.
    *
    * @return True if this call rejected the promise, false if it was already
    * rejected.
    *
    * @throws std::bad_alloc When constructing or capturing the exception fails.
    * @throws std::exception Any exception thrown by the EXCEPTION constructor or propagated by
    *         the stored reject callback.
    */
   template <class EXCEPTION, class... ARGS>
   bool Apply(ARGS&&... args) const noexcept(false);

   /**
    * @brief Check whether this rejector can still reject.
    *
    * @return True if already rejected, false otherwise.
    */
   operator bool() const noexcept;

private:
   /** @brief Callback performing the actual rejection. */
   mutable std::move_only_function<bool(std::exception_ptr)> impl_;
   /** @brief Set once this rejector has been applied. */
   mutable std::atomic<bool> rejected_{false};
};

}  // namespace promise
