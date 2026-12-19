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
#include <coroutine>
#include <memory>

namespace promise {

/**
 * @brief Type-erased promise interface, useful for storing promises in pointers.
 */
class VPromise {
public:
   /** @brief Default constructor. */
   VPromise() noexcept = default;

   /** @brief Copy constructor. */
   VPromise(VPromise const&) noexcept = default;

   /** @brief Move constructor. */
   VPromise(VPromise&&) noexcept = default;

   /** @brief Copy assignment. */
   VPromise& operator=(VPromise const&) noexcept = default;

   /** @brief Move assignment. */
   VPromise& operator=(VPromise&&) noexcept = default;

   /** @brief Virtual destructor for type erasure. */
   virtual ~VPromise() noexcept = default;

   /** @brief Type-erased awaitable interface for promises. */
   class Awaitable {
   public:
      /** @brief Default constructor. */
      Awaitable() noexcept = default;

      /** @brief Virtual destructor for polymorphic awaitables. */
      virtual ~Awaitable() noexcept = default;

      /** @brief Copy constructor. */
      Awaitable(Awaitable const&) noexcept = default;

      /** @brief Copy assignment. */
      Awaitable& operator=(Awaitable const&) noexcept = default;

      /** @brief Move constructor. */
      Awaitable(Awaitable&&) noexcept = default;

      /** @brief Move assignment. */
      Awaitable& operator=(Awaitable&&) noexcept = default;

      /**
       * @brief Check if the await can complete synchronously.
       *
       * @return True if ready to resume.
       *
       * @throws std::exception Any exception propagated by the concrete awaitable (for example
       *         std::bad_alloc when a lazily started coroutine cannot allocate its resolver).
       */
      virtual bool await_ready() const noexcept(false) = 0;
      /**
       * @brief Resume the await.
       *
       * @throws std::exception Any exception propagated by the concrete awaitable, in particular
       *         the stored rejection exception rethrown when the awaited promise was rejected.
       */
      virtual void await_resume() const noexcept(false) = 0;
      /**
       * @brief Suspend the coroutine and register continuation.
       *
       * @param h Awaiting coroutine handle.
       *
       * @throws std::exception Any exception propagated by the concrete awaitable (for example
       *         std::bad_alloc while registering the continuation).
       */
      virtual bool await_suspend(std::coroutine_handle<> h) const noexcept(false) = 0;
   };

   /**
    * @brief Detach the promise from this handle.
    *
    * @throws std::exception Any exception propagated by the concrete promise while normalizing
    *         its state before detaching.
    */
   virtual void VDetach() && noexcept(false) = 0;

   /**
    * @brief Access a type-erased awaitable.
    *
    * @throws std::bad_alloc When the type-erased awaitable cannot be allocated.
    */
   virtual Awaitable& VAwait() noexcept(false) = 0;
};

/**
 * @brief Owning pointer to a type-erased promise.
 */
using Pointer = std::unique_ptr<VPromise>;

}  // namespace promise
