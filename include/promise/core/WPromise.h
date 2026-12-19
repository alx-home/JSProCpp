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

#include "Promise.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <variant>

namespace promise::details {

/**
 * @brief Promise handle that owns shared state and supports co_await.
 *
 * This class is the public-facing handle over the shared promise details. It provides
 * awaitable behavior and exposes state inspection and chaining helpers (Then/Catch/Finally)
 * without revealing whether the underlying promise is resolver-less or resolver-based.
 *
 * @tparam T Value type (or void).
 * @tparam WITH_RESOLVER Whether the promise uses an external resolver.
 *
 * @note Resolver is attached on first start (MakePromise or coroutine initial_suspend).
 * @note State queries (Done/Value/Exception) assume the promise has been started.
 */
template <class T>
class WPromise : public promise::VPromise {
public:
   /** @brief Promise details type for non-resolver promises. */
   using Promise = promise::details::Promise<T, false>;
   /** @brief Promise details type for resolver-backed promises. */
   using RPromise = promise::details::Promise<T, true>;

   /** @brief Shared variant over non-resolver and resolver-backed details. */
   using Details = std::variant<std::shared_ptr<Promise>, std::shared_ptr<RPromise>>;
   /** @brief Promise resolved value type. */
   using return_type = T;

   /**
    * @brief Default coroutine promise type for resolver-less coroutines returning `Promise<T>`.
    *
    * Resolver-driven coroutines are selected by the `std::coroutine_traits` specialization below
    * when the coroutine function takes `Resolve<T>` or `Reject` parameters.
    */
   using promise_type = typename promise::Handle<T, false>::CoroutinePromiseType;

   /** @brief Copy constructor; the new handle shares ownership of the promise state. */
   WPromise(WPromise const& other);

   /** @brief Copy assignment; releases the previously owned promise first. */
   WPromise& operator=(WPromise const& other);

   /** @brief Move constructor; transfers the handle without changing the ownership count. */
   WPromise(WPromise&& other) noexcept;

   /** @brief Move assignment; releases the previously owned promise first. */
   WPromise& operator=(WPromise&& other) noexcept;

   /** @brief Destroy this promise handle; the last handle of a pending promise abandons it. */
   ~WPromise();

   /**
    * @brief Construct a promise handle from a callable.
    *
    * @param fun Callable used to create/start the promise.
    */
   template <class FUN>
      requires(function_constructible<FUN>)
   WPromise(FUN&& fun);

   class VAwaitable : public VPromise::Awaitable {
   public:
      /**
       * @brief Construct a type-erased awaitable from promise details.
       *
       * @param details Shared promise details.
       */
      explicit VAwaitable(Details details);

      /**
       * @brief Check if the promise can resume immediately.
       *
       * @return True if ready to resume.
       */
      bool await_ready() const final;

      /**
       * @brief Suspend the coroutine and register continuation.
       *
       * @param h Awaiting coroutine handle.
       */
      bool await_suspend(std::coroutine_handle<> h) const final;

      /**
       * @brief Resume the await and return or throw.
       *
       * @warning Throws if the promise was rejected.
       *
       * @throws (rejection) Rethrows the exception the promise was rejected with, unchanged.
       */
      void await_resume() const noexcept(false) final;

   private:
      Details details_;
   };

   class Awaitable {
   public:
      /**
       * @brief Construct an awaitable from promise details.
       *
       * @param details Shared promise details.
       */
      explicit Awaitable(Details details);

      /**
       * @brief Check if the promise can resume immediately.
       *
       * @return True if ready to resume.
       */
      bool await_ready() const;

      /**
       * @brief Suspend the coroutine and register continuation.
       *
       * @param h Awaiting coroutine handle.
       */
      bool await_suspend(std::coroutine_handle<> h) const;

      /**
       * @brief Resume the await and return the resolved value or throw.
       *
       * @return Resolved value for non-void promises.
       * @warning Throws if the promise was rejected.
       *
       * @throws (rejection) Rethrows the exception the promise was rejected with, unchanged, so its
       *         original dynamic type is preserved.
       */
      cref_or_void_t<T> await_resume() const noexcept(false);

      /**
       * @brief Resume the await and return the resolved value or throw.
       *
       * @return Resolved value for non-void promises.
       * @warning Throws if the promise was rejected.
       *
       * @throws (rejection) Rethrows the exception the promise was rejected with, unchanged, so its
       *         original dynamic type is preserved.
       */
      ref_or_void_t<T> await_resume() noexcept(false);

   private:
      Details details_;
   };

   /** @brief Build an awaitable adapter for this promise. */
   Awaitable operator co_await();

   /**
    * @brief Free-function co_await adapter.
    *
    * @param promise Promise to await.
    *
    * @return Awaitable adapter over the same shared state.
    */
   friend Awaitable operator co_await(WPromise const& promise) {
      return Awaitable{promise.details_};
   }

   /**
    * @brief Non-owning observer of this promise's shared state.
    *
    * A watcher keeps the state alive so another context (a pool, queue or any user-written
    * utility) can wait on the promise without being tied to its internals and without counting as
    * an owning handle. Because it does not count as a handle, dropping the last `WPromise` still
    * marks the promise abandoned and wakes anyone waiting for an awaiter.
    */
   class Watcher {
   public:
      Watcher() = default;

      /**
       * @brief Wait for the promise to be awaited.
       *
       * @param current_count Optional current use count to wait from a specific point.
       */
      void WaitAwaited(std::optional<std::size_t> current_count = std::nullopt) const;

      /**
       * @brief Wait for the promise to be resolved or rejected.
       */
      void WaitDone() const;

      /**
       * @brief Check if the promise is resolved or rejected.
       *
       * @return True if resolved or rejected.
       */
      [[nodiscard]] bool Done() const noexcept;

      /**
       * @brief Check if the watcher refers to a promise state.
       *
       * @return True when created from a `WPromise`.
       */
      [[nodiscard]] bool Valid() const noexcept;

   private:
      friend class WPromise;
      explicit Watcher(Details details) noexcept;

      Details details_{};
   };

   /**
    * @brief Obtain a non-owning observer of the promise state.
    *
    * The watcher can be stored and used from another thread after this handle (or every handle)
    * is gone, without preventing abandonment: dropping the last real handle still cancels or
    * flags the promise and wakes waits in progress.
    *
    * @return Watcher observing this promise.
    */
   [[nodiscard]] Watcher Watch() const noexcept;

   /**
    * @brief Check if the promise is resolved or rejected.
    *
    * @return True if resolved or rejected.
    */
   [[nodiscard]] bool Done() const noexcept;

   /**
    * @brief Check if the promise is rejected.
    *
    * @return True if rejected.
    */
   [[nodiscard]] bool Rejected() const noexcept;

   /**
    * @brief Check if the promise is resolved.
    *
    * @return True if resolved.
    */
   [[nodiscard]] bool Resolved() const noexcept;

   /**
    * @brief Get the resolved value (valid only when done and resolved).
    *
    * @return Resolved value.
    *
    * @warning Undefined if called before resolution.
    */
   template <class...>
      requires(!std::is_void_v<T>)
   [[nodiscard]] cref_or_void_t<T> Value() const noexcept;

   /**
    * @brief Get the resolved value (valid only when done and resolved).
    *
    * @return Resolved value.
    *
    * @warning Undefined if called before resolution.
    */
   template <class...>
      requires(!std::is_void_v<T>)
   [[nodiscard]] ref_or_void_t<T> Value() noexcept;

   /**
    * @brief Get the stored exception (valid when rejected).
    *
    * @return Stored exception pointer.
    */
   [[nodiscard]] std::exception_ptr Exception() const noexcept;

   /**
    * @brief Get the number of awaiters currently waiting on this promise.
    *
    * @return Number of awaiters.
    */
   [[nodiscard]] std::size_t Awaiters() const noexcept;

   /**
    * @brief Get the total number of awaiter registrations on this promise.
    *
    * @return Total number of awaiter registrations.
    */
   [[nodiscard]] std::size_t UseCount() const noexcept;

   /**
    * @brief Wait for the promise to be awaited.
    *
    * @param current_count Optional current use count to wait from a specific point.
    */
   void WaitAwaited(std::optional<std::size_t> current_count = std::nullopt) const;

   /**
    * @brief Wait for the promise to be resolved or rejected.
    */
   void WaitDone() const;

   /**
    * @brief Register a handler invoked if the last handle is dropped or cancellation is requested.
    *
    * WPromise's destructor normally blocks until a pending promise completes. The handler gives
    * the promise owner a chance to cancel the underlying operation and complete the promise
    * (typically by rejecting it), so dropping the last handle returns promptly. Abandonment only
    * happens when the last owning handle is gone: dropping one copy out of several, or dropping a
    * source that still has registered continuations, is not an abandonment.
    *
    * The handler receives `true` when the last handle was dropped while the promise was still
    * pending (no consumer remains) and `false` when `Cancel()` requested cancellation explicitly.
    * It is not invoked when the promise completed concurrently with the drop. It must not throw
    * and must ensure the promise completes, because the dropping destructor waits for completion
    * afterwards. A plain detached promise is never abandoned: dropping remaining handles after
    * `Detach()` does not invoke the handler. A cancellation-aware promise detached with no
    * remaining awaiter is cancelled explicitly instead (handler invoked with `abandoned == false`).
    *
    * @param handler Callback to run on abandonment or cancellation; may be empty to remove it.
    */
   void OnAbandon(std::move_only_function<void(bool abandoned)> handler);

   /**
    * @brief Explicitly request cancellation of a pending promise.
    *
    * Invokes the registered `OnAbandon` handler with `abandoned == false` if the promise is not
    * done. If the underlying operation already completed, or if no handler is registered, this
    * does nothing and leaves the promise untouched (a later dropped handle is still diagnosed).
    * Does not wait for completion and does not consume or invalidate this handle.
    */
   void Cancel() const noexcept;

   /**
    * @brief Chain a continuation to run on resolve.
    *
    * @tparam FUN Type of the continuation function.
    * @tparam ARGS Types of arguments to forward to the continuation.
    *
    * @param func Continuation to invoke on resolve.
    * @param args Arguments forwarded to the continuation.
    *
    * @return Chained promise.
    * @note Best practice: store the returned promise or call Detach().
    */
   template <class FUN, class SELF, class... ARGS>
   [[nodiscard("Either store this promise or call Detach()")]] constexpr ThenReturn<FUN>
   Then(this SELF&& self, FUN&& func, ARGS&&... args);

   /**
    * @brief Chain a continuation to run on rejection.
    *
    * @tparam FUN Type of the continuation function.
    * @tparam ARGS Types of arguments to forward to the continuation.
    *
    * @param func Continuation to invoke on rejection.
    * @param args Arguments forwarded to the continuation.
    *
    * @return Chained promise.
    * @note Best practice: store the returned promise or call Detach().
    */
   template <class FUN, class SELF, class... ARGS>
   [[nodiscard("Either store this promise or call Detach()")]] constexpr CatchReturn<T, FUN>
   Catch(this SELF&& self, FUN&& func, ARGS&&... args);

   /**
    * @brief Chain a continuation that runs regardless of outcome.
    *
    * @tparam FUN Type of the continuation function.
    *
    * @param func Continuation to invoke after resolve or reject.
    *
    * @return Chained promise.
    * @note Best practice: store the returned promise or call Detach().
    */
   template <class FUN, class SELF>
   [[nodiscard("Either store this promise or call Detach()")]] constexpr FinallyReturn<T>
   Finally(this SELF&& self, FUN&& func);

   /**
    * @brief Chain a continuation that runs regardless of outcome.
    *
    * @tparam FUN Type of the continuation function.
    *
    * @param func Continuation to invoke after resolve or reject.
    *
    * @return Chained promise.
    * @note Best practice: store the returned promise or call Detach().
    */
   template <class T2, class SELF>
   [[nodiscard("Either store this promise or call Detach()")]] constexpr WPromise<T2> Race(
     this SELF&&                         self,
     WPromise<T2>&&                      race_promise,
     std::shared_ptr<Resolve<T2>> const& resolve,
     std::shared_ptr<Reject> const&      reject
   );

   /**
    * @brief Create a resolved promise without starting a coroutine.
    *
    * @tparam ARGS Types of arguments to forward to the resolved value constructor.
    *
    * @param args Constructor args for the resolved value (if any).
    *
    * @return Resolved promise.
    */
   template <class... ARGS>
   static constexpr WPromise<T> Resolve(ARGS&&... args);

   /**
    * @brief Create a rejected promise without starting a coroutine.
    *
    * @tparam ARGS Types of arguments to forward to the rejection value constructor.
    *
    * @param args Constructor args for the rejection value (if any).
    *
    * @return Rejected promise.
    */
   template <class... ARGS>
   static constexpr WPromise<T> Reject(ARGS&&... args);

   /**
    * @brief Create a rejected promise without starting a coroutine.
    *
    * @tparam ARGS Types of arguments to forward to the rejection value constructor.
    *
    * @param args Constructor args for the rejection value (if any).
    *
    * @return Rejected promise.
    */
   template <class EXCEPTION, class... ARGS>
   static constexpr WPromise<T> Reject(ARGS&&... args);

   /**
    * @brief Create a pending promise with resolve and reject handles.
    *
    * @return Tuple of promise handle, resolve handle, and reject handle.
    */
   static constexpr std::
     tuple<WPromise<T>, std::shared_ptr<promise::Resolve<T>>, std::shared_ptr<promise::Reject>>
     Create();

   /**
    * @brief Detach so the promise can live independently of this handle.
    *
    * Relinquishes this handle (it no longer counts as an owning handle). A pending plain promise
    * is marked detached: it keeps itself alive until completion and is never abandoned, even when
    * no other handle remains; dropping other copies afterwards neither cancels nor reports it.
    *
    * A pending cancellation-aware promise (registered `OnAbandon` handler) with no remaining
    * awaiter cannot be detached fire-and-forget: `Detach()` cancels it explicitly (handler
    * invoked with `abandoned == false`) and waits for completion, so the underlying operation
    * cannot acquire a resource nobody will release. A source handle consumed by an rvalue chain
    * (`Then`/`Catch`/`Finally`/`Race`) still has its continuation as an awaiter and is detached
    * normally.
    *
    * @note Best practice: detach only when the promise must outlive this handle.
    */
   void Detach() &&;

   /**
    * @brief Type-erased detach for VPromise.
    */
   void VDetach() && override;

   /**
    * @brief Convert to a shared pointer of a type-erased promise.
    *
    * @tparam TYPE Type of the type-erased promise (defaults to VPromise).
    *
    * @return Shared pointer to a type-erased promise.
    */
   template <class TYPE = promise::VPromise>
   [[nodiscard]] std::shared_ptr<TYPE> ToPointer() &&;

private:
   Details details_{};

   /**
    * @brief Start a directly called coroutine that has not been attached to a resolver yet.
    *
    * Coroutine functions returning `Promise<T>` produce a suspended coroutine object. When such
    * an object is obtained by calling the coroutine directly (outside MakePromise / a factory),
    * every consuming entry point calls this helper first so the coroutine starts lazily on first
    * use. Already started promises are left untouched. Thread-safe and idempotent.
    */
   void EnsureStarted() const noexcept;

   /**
    * @brief Increment the ownership count of every non-null alternative in @p details.
    */
   static void AddHandles(Details const& details) noexcept;

   /**
    * @brief Release one handle from @p details and clear it.
    *
    * When this was the last handle of a pending promise with no awaiters and no handler, the
    * promise is abandoned and this call waits for it to complete. When awaiters remain the state
    * is pinned so the registered continuations can complete it.
    */
   static void ReleaseDetails(Details& details) noexcept;

   /**
    * @brief Type-erased awaitable for VPromise.
    *
    * @return Reference to a type-erased awaitable wrapper.
    */
   VPromise::Awaitable& VAwait() final;

   /**
    * @brief Construct from shared promise details.
    *
    * @tparam WITH_RESOLVER Whether the promise uses an external resolver.
    *
    * @param details Shared promise state.
    */
   template <bool WITH_RESOLVER>
   WPromise(std::shared_ptr<promise::details::Promise<T, WITH_RESOLVER>> details);

   /**
    * @brief Construct from shared promise details.
    *
    * @param details Shared promise state.
    */
   WPromise(Details details);

   /**
    * @brief Chain a continuation to run on resolve.
    *
    * @tparam FUN Type of the continuation function.
    * @tparam ARGS Types of arguments to forward to the continuation.
    *
    * @param func Continuation to invoke on resolve.
    * @param args Arguments forwarded to the continuation.
    *
    * @return Chained promise.
    * @note Best practice: store the returned promise or call Detach().
    */
   template <class FUN, class SELF, class... ARGS>
   [[nodiscard("Either store this promise or call Detach()")]] constexpr ThenReturn<FUN>
   ThenImpl(this SELF&& self, FUN&& func, ARGS&&... args);

   /**
    * @brief Chain a continuation to run on rejection.
    *
    * @tparam FUN Type of the continuation function.
    * @tparam ARGS Types of arguments to forward to the continuation.
    *
    * @param func Continuation to invoke on rejection.
    * @param args Arguments forwarded to the continuation.
    *
    * @return Chained promise.
    * @note Best practice: store the returned promise or call Detach().
    */
   template <class FUN, class SELF, class... ARGS>
   [[nodiscard("Either store this promise or call Detach()")]] constexpr CatchReturn<T, FUN>
   CatchImpl(this SELF&& self, FUN&& func, ARGS&&... args);

   /**
    * @brief Chain a continuation that runs regardless of outcome.
    *
    * @tparam FUN Type of the continuation function.
    *
    * @param func Continuation to invoke after resolve or reject.
    *
    * @return Chained promise.
    * @note Best practice: store the returned promise or call Detach().
    */
   template <class FUN, class SELF>
   [[nodiscard("Either store this promise or call Detach()")]] constexpr FinallyReturn<T>
   FinallyImpl(this SELF&& self, FUN&& func);

   template <class, bool>
   friend class IPromise;

   friend Promise;
   friend RPromise;
   template <class, bool>
   friend class ::promise::details::Promise;
};

/** @brief Deduction guide for promise-returning callables. */
template <class FUN>
   requires(function_constructible<FUN> && IS_PROMISE_FUNCTION<FUN>)
WPromise(FUN&& fun) -> WPromise<return_or_void_t<return_t<FUN>>>;

/** @brief Deduction guide for value-returning callables. */
template <class FUN>
   requires(function_constructible<FUN> && !IS_PROMISE_FUNCTION<FUN>)
WPromise(FUN&& fun) -> WPromise<WReturn<FUN>>;

/**
 * @brief Promise handle that owns shared state and supports co_await.
 *
 * @tparam T Value type (or void).
 * @tparam WITH_RESOLVER Whether the promise uses an external resolver.
 */
template <class T, bool WITH_RESOLVER>
class IPromise : public WPromise<T> {
public:
   /** @brief Parent public promise handle type. */
   using Parent = WPromise<T>;
   /** @brief Concrete details type for this resolver mode. */
   using Details = promise::details::Promise<T, WITH_RESOLVER>;
   /** @brief Coroutine promise_type associated with this handle. */
   using promise_type = typename Details::promise_type;
   /** @brief Promise resolved value type. */
   using return_type = T;

   /**
    * @brief co_await operator for resolver-less promises.
    */
   using WPromise<T>::operator co_await;

   /**
    * @brief Check if the promise is resolved or rejected.
    * @return True if resolved or rejected.
    */
   using WPromise<T>::Done;

   /**
    * @brief Get the resolved value (valid only when done and resolved).
    * @return Resolved value.
    * @warning Undefined if called before resolution.
    */
   using WPromise<T>::Value;

   /**
    * @brief Get the stored exception (valid when rejected).
    * @return Stored exception pointer.
    */
   using WPromise<T>::Exception;

   /**
    * @brief Get the number of awaiters currently waiting on this promise.
    * @return Number of awaiters.
    */
   using WPromise<T>::Awaiters;

   /**
    * @brief Chain a continuation to run on resolve.
    * @param func Continuation to invoke on resolve.
    * @param args Arguments forwarded to the continuation.
    * @return Chained promise.
    * @note Best practice: store the returned promise or call Detach().
    */
   using WPromise<T>::Then;

   /**
    * @brief Chain a continuation to run on rejection.
    * @param func Continuation to invoke on rejection.
    * @param args Arguments forwarded to the continuation.
    * @return Chained promise.
    * @note Best practice: store the returned promise or call Detach().
    */
   using WPromise<T>::Catch;

   /**
    * @brief Chain a continuation that runs regardless of outcome.
    * @param func Continuation to invoke after resolve or reject.
    * @return Chained promise.
    * @note Best practice: store the returned promise or call Detach().
    */
   using WPromise<T>::Finally;

   /**
    * @brief Create a resolved promise without starting a coroutine.
    * @param args Constructor args for the resolved value (if any).
    * @return Resolved promise.
    */
   using WPromise<T>::Resolve;

   /**
    * @brief Create a rejected promise without starting a coroutine.
    * @param args Constructor args for the rejection value (if any).
    * @return Rejected promise.
    */
   using WPromise<T>::Reject;

   /**
    * @brief Detach so the promise can live independently of this handle.
    *
    * Same contract as `WPromise::Detach()`: the detached handle stops counting as an owning
    * handle; a plain pending promise is exempted from abandonment while a cancellation-aware
    * promise with no remaining awaiter is cancelled explicitly and awaited.
    *
    * @return Reference to promise details.
    * @note Best practice: detach only when the promise must outlive this handle.
    */
   Promise<T, WITH_RESOLVER>& Detach() &&;

   /**
    * @brief Type-erased detach for VPromise.
    */
   using WPromise<T>::VDetach;

   /**
    * @brief Convert to a shared pointer of a type-erased promise.
    * @return Shared pointer to a type-erased promise.
    */
   using WPromise<T>::ToPointer;

   /**
    * @brief Start a resolver-less promise.
    * @return This promise handle (lvalue) or detached handle (rvalue).
    * @note Best practice: keep or detach the handle immediately after starting.
    */
   template <class SELF>
      requires(!WITH_RESOLVER)
   Promise<T, WITH_RESOLVER>& operator()(this SELF&& self);

   /**
    * @brief Start a resolver-style promise with a resolver.
    * @param resolver Resolver to drive the promise.
    * @return This promise handle (lvalue) or detached handle (rvalue).
    * @note Best practice: keep or detach the handle immediately after starting.
    */
   template <class SELF>
      requires(WITH_RESOLVER)
   Promise<T, WITH_RESOLVER>&
   operator()(this SELF&& self, std::unique_ptr<promise::Resolver<T>>&& resolver);

private:
   /**
    * @brief Type-erased awaitable for VPromise.
    * @return Reference to a type-erased awaitable wrapper.
    */
   using WPromise<T>::VAwait;

   /**
    * @brief Construct from shared promise details.
    * @param details Shared promise state.
    */
   using WPromise<T>::WPromise;

   /**
    * @brief Construct from coroutine handle.
    * @param handle Coroutine handle.
    */
   IPromise(Details::handle_type handle);

   friend Details;
   friend typename Details::PromiseType;
   template <class, bool>
   friend class ::promise::details::Promise;
};

}  // namespace promise::details

namespace std {
/**
 * @brief Selects the internal coroutine promise type for the generic `Promise<T>` return type.
 *
 * Only the first explicit parameter decides whether the coroutine is resolver-driven: a first
 * parameter of type `Resolve<T>` or `Reject` selects the resolver-driven promise type, every
 * other coroutine returning `Promise<T>` is resolver-less.
 *
 * For non-static member functions and lambdas, the compiler prepends the implicit object
 * parameter (a reference to the class type) to ARGS..., so it is skipped when locating the first
 * explicit parameter.
 */
template <class T, class... ARGS>
struct coroutine_traits<promise::details::WPromise<T>, ARGS...> {
private:
   template <class ARG>
   static constexpr bool IS_RESOLVER_CONTEXT =
     promise::IS_RESOLVER<ARG> || promise::IS_REJECTOR<ARG>;

   template <class... CONTEXT>
   struct FirstParameter {
      using type = void;
   };

   template <class FIRST, class... REST>
   struct FirstParameter<FIRST, REST...> {
      using type = FIRST;
   };

   template <class OBJECT, class FIRST, class... REST>
      requires(
        std::is_reference_v<OBJECT> && std::is_class_v<std::remove_cvref_t<OBJECT>>
        && !IS_RESOLVER_CONTEXT<OBJECT>
      )
   struct FirstParameter<OBJECT, FIRST, REST...> {
      using type = FIRST;
   };

   using FIRST_PARAMETER = typename FirstParameter<ARGS...>::type;

public:
   static constexpr bool WITH_RESOLVER = IS_RESOLVER_CONTEXT<FIRST_PARAMETER>;
   using promise_type                  = std::conditional_t<
     WITH_RESOLVER,
     typename promise::Handle<T, true>::CoroutinePromiseType,
     typename promise::Handle<T, false>::CoroutinePromiseType>;
};
}  // namespace std
