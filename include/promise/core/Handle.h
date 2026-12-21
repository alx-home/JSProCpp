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

#include "ValuePromise.h"
#include "Resolver.h"
#include "ConditionVariable.h"

#include <utils/Scoped.h>
#include <atomic>
#include <cassert>
#include <coroutine>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <type_traits>

namespace promise {
/**
 * @brief Type-erased awaitable wrapper for promises.
 *
 * This class allows promises to be awaited without knowing their concrete type.
 */
struct Function {
   /** @brief Virtual destructor for type erasure. */
   virtual ~Function() noexcept = default;
};

/**
 * @brief Base coroutine handle implementation used by promise details.
 *
 * @tparam T Promise value type.
 * @tparam WITH_RESOLVER Whether resolution is driven by an external resolver.
 */
template <class T, bool WITH_RESOLVER>
class Handle : public ValuePromise<T> {
protected:
   struct PromiseType;
   /** @brief Coroutine handle type for this promise. */
   using handle_type = std::coroutine_handle<PromiseType>;
   /** @brief Promise implementation type (resolver-based or resolver-less). */
   using Promise = details::IPromise<T, WITH_RESOLVER>;
   /** @brief Value promise base class type. */
   using ValuePromise = promise::ValuePromise<T>;
   /** @brief Lock guard type for shared mutex synchronization. */
   using Locker = std::unique_lock<std::shared_mutex>;

   /**
    * @brief Returned promise type for this handle.
    */
   static constexpr bool IS_VOID = WITH_RESOLVER || std::is_void_v<T>;

   struct VoidPromiseType {
   public:
      /**
       * @brief Return void from the coroutine.
       *
       * @param self Promise type context.
       */
      template <class SELF>
      void return_void(this SELF&& self) noexcept {
         (void)self;
         assert(!self.delayed_return_);
      }
   };

   struct ValuePromiseType {
   public:
      /**
       * @brief Return a value from the coroutine.
       *
       * @param self Promise type context.
       * @param value Value to return.
       *
       * @throws std::exception Any exception thrown while constructing the stored value.
       */
      template <class FROM, class SELF>
         requires(std::is_convertible_v<FROM, T>)
      void return_value(this SELF&& self, FROM&& value) noexcept(false) {
         assert(!self.delayed_return_);
         self.delayed_return_.emplace(std::forward<FROM>(value));
      }
   };

   struct PromiseType : std::conditional_t<IS_VOID, VoidPromiseType, ValuePromiseType> {
      /** @brief Parent promise implementation type. */
      using Parent = details::Promise<T, WITH_RESOLVER>;

   private:
      Parent* parent_{};

   public:
      PromiseType() noexcept = default;

      PromiseType(PromiseType const&) noexcept           = delete;
      PromiseType(PromiseType&&) noexcept                = delete;
      PromiseType operator=(PromiseType const&) noexcept = delete;
      PromiseType operator=(PromiseType&&) noexcept      = delete;

      ~PromiseType() noexcept = default;

      /**
       * @brief Get the return object for this promise.
       *
       * @return Promise handle for the coroutine.
       *
       * @throws std::bad_alloc When allocating the promise state or handle fails.
       */
      details::WPromise<T> get_return_object() noexcept(false);

      /**
       * @brief Get the parent promise details.
       *
       * @return Parent promise details pointer.
       */
      Parent* GetParent() const noexcept;

      struct InitSuspend {
         /** @brief Parent promise reference. */
         Parent& self_;

         /** @brief Check whether initial suspension can be skipped. */
         [[nodiscard]] constexpr bool await_ready() const noexcept;

         /**
          * @brief Suspend the coroutine at initial suspension.
          *
          * @param h Coroutine handle.
          */
         constexpr void await_suspend(std::coroutine_handle<> h) const noexcept;

         /**
          * @brief Complete initial suspend and attach a resolver.
          * @note Best practice: create resolver promises via MakePromise/MakeRPromise.
          *
          * @throws Nothing. The specifier is part of the coroutine protocol; the only failure mode
          *         is a debug assertion when the promise was not created through
          *         MakePromise/MakeRPromise/WPromise.
          */
         constexpr void await_resume() const noexcept(false);
      };
      /** @brief Final suspension point (never suspends, coroutine is destroyed). */
      using FinalSuspend = std::suspend_never;

      /**
       * @brief Initial suspend hook.
       *
       * @return Awaitable initial suspend object.
       */
      InitSuspend initial_suspend() noexcept;

      /**
       * @brief Final suspend hook.
       *
       * @return Final suspend awaitable.
       */
      FinalSuspend final_suspend() noexcept;

      /**
       * @brief Handle an unhandled exception in the coroutine.
       */
      void unhandled_exception() noexcept;

      /**
       * @brief Await a promise-producing callable by turning it into a promise handle.
       *
       * @throws std::bad_alloc When creating the promise fails.
       * @throws std::exception Any exception thrown by the callable or its arguments.
       */
      template <class FUN>
         requires(IS_PROMISE_FUNCTION<FUN>)
      details::WPromise<return_t<return_t<FUN>>> await_transform(FUN&& fun) noexcept(false);

      template <class FUN>
         requires(!IS_PROMISE_FUNCTION<FUN>)
      FUN&& await_transform(FUN&& fun) noexcept;

      /** @brief Grants the Promise type access to PromiseType's private members. */
      friend Promise;
      /** @brief Grants the enclosing Handle<T, WITH_RESOLVER> access to PromiseType's private
       * members. */
      friend Handle;

   private:
      /** @brief Storage for a value-returning coroutine result pending finalization. */
      struct ValueReturn {
         /** @brief Stored exception when the coroutine failed. */
         std::exception_ptr exception_{};
         /** @brief Stored value when the coroutine returned normally. */
         std::optional<T> value_{};

         /** @brief Construct an empty delayed return. */
         ValueReturn() noexcept = default;

         /**
          * @brief Construct a delayed return holding an exception.
          *
          * @param exception Exception to store.
          */
         explicit ValueReturn(std::exception_ptr exception) noexcept
            : exception_(std::move(exception)) {}

         /**
          * @brief Construct a delayed return holding a value.
          *
          * @tparam FROM Convertible value type.
          *
          * @param value Value to store.
          *
          * @throws std::exception Any exception thrown while constructing the stored value.
          */
         template <class FROM>
            requires(std::is_convertible_v<FROM, T>)
         explicit ValueReturn(FROM&& value) noexcept(false)
            : value_(std::in_place, std::forward<FROM>(value)) {}
      };

      /** @brief Storage for delayed return values pending coroutine finalization. */
      using ReturnValue = std::conditional_t<IS_VOID, std::exception_ptr, ValueReturn>;

      std::optional<ReturnValue> delayed_return_{};
   };

   /**
    * @brief Construct a promise handle from a coroutine handle.
    *
    * @param handle Coroutine handle to manage.
    */
   explicit Handle(handle_type handle) noexcept;

protected:
   /**
    * @brief Records this handle as the owner of its coroutine promise_state.
    *
    * @note Called from the *derived* constructor body, never from the base constructor: the
    *       downcast below is only valid once the most-derived object exists, and doing it earlier
    *       is undefined behaviour that `-fsanitize=vptr` reports.
    */
   void AttachParent() noexcept;

public:
   /** @brief Coroutine promise type selected by `std::coroutine_traits` for `Promise<T>`. */
   using CoroutinePromiseType = PromiseType;

   /**
    * @brief Check if resolved using an existing lock.
    *
    * @param lock Active lock for thread-safe access.
    *
    * @return True if resolved.
    */
   template <class SELF>
   [[nodiscard]] bool IsResolved(this SELF&& self, Lock lock) noexcept;

   /**
    * @brief Check if done using an existing lock.
    *
    * @param lock Active lock for thread-safe access.
    *
    * @return True if resolved or rejected.
    */
   template <class SELF>
   [[nodiscard]] bool IsDone(this SELF&& self, Lock lock) noexcept;

   /**
    * @brief Wait for the promise to be resolved or rejected.
    */
   /**
    * @throws std::system_error When locking the promise mutex fails.
    */
   void WaitDone() noexcept(false);

   /**
    * @brief Wait for the promise to be awaited.
    *
    * @param current_count Optional current use count to wait from a specific point.
    *
    * @throws std::system_error When locking or waiting on the promise condition variable fails.
    */
   template <class SELF>
   void WaitAwaited(
     this SELF const&           self,
     std::optional<std::size_t> current_count = std::nullopt
   ) noexcept(false);

   /**
    * @brief Check if rejected using an existing lock.
    *
    * @param lock Active lock for thread-safe access.
    *
    * @return True if rejected.
    */
   template <class SELF>
   [[nodiscard]] bool IsRejected(this SELF&& self, Lock) noexcept;

   /**
    * @brief Check if rejected using an existing lock.
    *
    * @param lock Active lock for thread-safe access.
    *
    * @return True if rejected.
    *
    * @throws std::system_error When locking the promise mutex fails.
    */
   template <class SELF>
   [[nodiscard]] bool IsRejected(this SELF&& self) noexcept(false);

   /**
    * @brief Check if done.
    *
    * @return True if resolved or rejected.
    *
    * @throws std::system_error When locking the promise mutex fails.
    */
   template <class SELF>
   [[nodiscard]] bool IsDone(this SELF&& self) noexcept(false);

   /**
    * @brief Resume awaiters once resolved.
    *
    * @param lock Active lock for thread-safe access.
    *
    * @throws std::exception Any exception propagated by a resumed coroutine or registered awaiter
    *         callback.
    */
   template <class SELF>
   void OnResolved(this SELF&& self, std::unique_lock<std::shared_mutex>& lock) noexcept(false);

   /**
    * @brief Detach the promise details from this handle.
    *
    * The detached handle is relinquished: it is removed from the owning handle count. A pending
    * promise is marked detached and keeps itself alive (self_owned_) until it completes; a
    * detached promise is never abandoned, even when no other handle remains.
    *
    * @param self Shared ownership of the promise details.
    *
    * @return Reference to promise details.
    *
    * @throws std::system_error When locking or waiting on the promise state fails. Exceptions
    *         thrown by an abandon/cancellation handler are swallowed internally.
    */
   details::Promise<T, WITH_RESOLVER>& Detach(
     std::shared_ptr<details::Promise<T, WITH_RESOLVER>>&& self
   ) && noexcept(false);

   /**
    * @brief Whether this promise was detached as fire-and-forget.
    *
    * @return True once Detach() handed ownership of a pending promise to its own state.
    */
   [[nodiscard]] bool IsDetached() noexcept;

   /** @brief Type-erased detach hook used by VPromise. */
   void VDetach() && noexcept override;

   /** @brief Destroy the handle and release coroutine state. */
   ~Handle() noexcept;

   /** @brief Non-movable handle type. */
   Handle(Handle&& rhs) noexcept = delete;

   /** @brief Non-copyable handle type. */
   Handle(Handle const& rhs) noexcept = delete;

   /** @brief Non-movable handle type. */
   Handle& operator=(Handle&& rhs) noexcept = delete;

   /** @brief Non-copyable handle type. */
   Handle& operator=(Handle const& rhs) noexcept = delete;

   /**
    * @brief Check if the coroutine handle is cleared.
    *
    * @param lock Active lock for thread-safe access.
    *
    * @return True if the coroutine is complete.
    */
   [[nodiscard]] bool Done(Lock lock) const noexcept;

   /**
    * @brief Record that a new owning promise handle refers to this state.
    *
    * Handles are reference-counted so that abandonment only happens when the last handle is gone:
    * dropping one copy out of several is a normal shared-ownership event, not an abandonment.
    *
    * @note Uses the default (sequentially consistent) ordering: this helper does not know the
    *       caller's synchronization context, and picking a weaker order here would silently weaken
    *       every caller. Callers that need a weaker order must synchronize through their own
    *       atomic, not through this helper.
    */
   void AddHandle() noexcept { handles_.fetch_add(1); }

   /**
    * @brief Record that one owning promise handle stopped referring to this state.
    *
    * @return The number of handles still alive.
    *
    * @note Uses the default (sequentially consistent) ordering for the same reason as
    *       AddHandle(): the decrement is a generic bookkeeping step and the caller owns the
    *       surrounding synchronization. The result is the count observed after this removal, so a
    *       return value of zero means this was the last handle.
    */
   [[nodiscard]] std::size_t RemoveHandle() noexcept { return handles_.fetch_sub(1) - 1; }

protected:
   /** @brief Shared mutex protecting promise state. */
   mutable std::shared_mutex mutex_{};
   /** @brief Condition variable for notifying state changes. */
   mutable ConditionVariable cv_{};

   /** @brief Coroutine handle for the promise execution context. */
   handle_type handle_{nullptr};
   /** @brief Shared ownership of the promise implementation. */
   std::shared_ptr<details::Promise<T, WITH_RESOLVER>> self_owned_{nullptr};
   /**
    * @brief Shared resolver/state storage used by the promise in both modes.
    *
    * This member backs internal resolution/state handling regardless of
    * WITH_RESOLVER. It is only externally exposed as a resolver when
    * WITH_RESOLVER is true.
    */
   std::shared_ptr<Resolver<T>> resolver_{nullptr};

   /** @brief Number of owning promise handles currently referring to this state. */
   std::atomic<std::size_t> handles_{0};
   /** @brief Set once no external handle can await this promise anymore. */
   std::atomic<bool> abandoned_{false};
   /** @brief Set once cancellation was requested or an abandon handler ran; suppresses duplicates.
    */
   std::atomic<bool> cancel_requested_{false};
   /** @brief Set once this promise was detached as fire-and-forget. */
   bool detached_{false};

public:
   /** @brief Promise implementation interface. */
   friend class details::IPromise<T, WITH_RESOLVER>;
   /** @brief Base value promise class. */
   friend ValuePromise;
   friend class Resolver<T>;

   /** @brief Grants the enclosing Handle<T, WITH_RESOLVER> access to PromiseType's private members.
    *
    * @warning For testing purposes only - this is not intended for general use.
    */
   friend struct ::promise::Test;
};

}  // namespace promise
