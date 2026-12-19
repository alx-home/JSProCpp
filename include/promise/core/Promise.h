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

#include "Handle.h"
#include "Memcheck.h"

#include <utils/Scoped.h>
#include <cassert>
#include <coroutine>
#include <exception>
#include <functional>
#include <memory>
#include <tuple>
#include <type_traits>
#include <variant>

namespace promise::details {
template <class T>
class WPromise;

/**
 * @brief Promise coroutine implementation with optional resolver support.
 *
 * This class implements the promise_type for C++20 coroutines, providing awaitable
 * semantics and continuation chaining. It supports two modes:
 * - Resolver-less mode (WITH_RESOLVER=false): Promise completes via co_return
 * - Resolver mode (WITH_RESOLVER=true): Promise completes via external resolver
 *
 * @tparam T The value type that the promise resolves to. Can be void for promises
 *           that don't produce a value.
 * @tparam WITH_RESOLVER Boolean flag indicating whether the promise uses an external
 *                       resolver (true) or completes via co_return (false).
 *
 * The class provides:
 * - Coroutine awaitable interface (await_ready, await_suspend, await_resume)
 * - Promise chaining via Then(), Catch(), and Finally() methods
 * - Static factory methods for creating resolved/rejected promises
 * - Thread-safe access through internal locking mechanisms
 * - Exception handling and propagation through the promise chain
 *
 * @note Move operations are deleted; promises cannot be moved or copied.
 *       Move operations are handled in the WPromise wrapper, which manages shared ownership of the
 * promise details.
 */
template <class T, bool WITH_RESOLVER>
class Promise
   : public Handle<T, WITH_RESOLVER>
   , public std::enable_shared_from_this<Promise<T, WITH_RESOLVER>>
#ifdef JSPROCPP_MEMCHECK
   , public Refcount
#endif  // JSPROCPP_MEMCHECK
{
public:
   /** @brief Coroutine promise_type produced by this details implementation. */
   using promise_type = Handle<T, WITH_RESOLVER>::PromiseType;

   using std::enable_shared_from_this<Promise<T, WITH_RESOLVER>>::shared_from_this;

protected:
   friend class details::IPromise<T, WITH_RESOLVER>;
   friend class details::WPromise<T>;

   /** @brief Value promise base class type. */
   using ValuePromise = Handle<T, WITH_RESOLVER>::ValuePromise;
   /** @brief Coroutine handle type for this promise. */
   using handle_type = Handle<T, WITH_RESOLVER>::handle_type;
   /** @brief Lock guard type for shared mutex synchronization. */
   using Locker = typename Handle<T, WITH_RESOLVER>::Locker;

   /** @brief Boolean constant indicating whether this is a void promise. */
   static constexpr bool IS_VOID = std::is_void_v<T>;

private:
   using Handle<T, WITH_RESOLVER>::Handle;

   /**
    * @brief Constructor for the Promise class.
    *
    * @param handle Coroutine handle to manage.
    *
    * @throws std::bad_alloc When memory-tracking registration fails (JSPROCPP_MEMCHECK builds).
    */
   explicit Promise(handle_type handle) noexcept(false);

public:
   /**
    * @brief Destructor for the Promise class.
    *
    * Ensures that the coroutine handle is properly cleaned up and that any unresolved promises are
    * detected in debug mode.
    */
   ~Promise() noexcept override;

   /** @brief Non-movable promise details type. */
   Promise(Promise&& rhs) noexcept = delete;

   /** @brief Non-movable promise details type. */
   Promise& operator=(Promise&& rhs) noexcept = delete;

   /** @brief Non-copyable promise details type. */
   Promise(Promise const&) noexcept = delete;

   /** @brief Non-copyable promise details type. */
   Promise& operator=(Promise const&) noexcept = delete;

private:
   /**
    * @brief Check if the promise can resume immediately.
    *
    * @return True if ready to resume.
    *
    * @throws std::system_error When locking the promise mutex fails.
    */
   bool await_ready() noexcept(false);

   /**
    * @brief Suspend the coroutine and register continuation.
    *
    * @param h Awaiting coroutine handle.
    *
    * @throws std::system_error When locking the promise mutex fails.
    * @throws std::bad_alloc When registering the continuation fails.
    */
   bool await_suspend(std::coroutine_handle<> h) noexcept(false);

   /**
    * @brief Resume the await and return the resolved value or throw.
    *
    * @return Resolved value for non-void promises.
    *
    * @throws (rejection) Rethrows the exception the promise was rejected with, unchanged, so its
    *         original dynamic type is preserved. Nothing is thrown for a resolved promise.
    */
   cref_or_void_t<T> await_resume() const noexcept(false);

   /**
    * @brief Resume the await and return the resolved value or throw.
    *
    * @return Resolved value for non-void promises.
    *
    * @throws (rejection) Rethrows the exception the promise was rejected with, unchanged, so its
    *         original dynamic type is preserved. Nothing is thrown for a resolved promise.
    */
   ref_or_void_t<T> await_resume() noexcept(false);

   /**
    * @brief Start a resolver-less promise.
    *
    * @throws std::exception Any exception propagated while resuming the coroutine.
    */
   template <class...>
      requires(!WITH_RESOLVER)
   void operator()() noexcept(false);

   /**
    * @brief Start a resolver-style promise with a resolver.
    *
    * @param resolver Resolver to drive the promise.
    *
    * @throws std::exception Any exception propagated while resuming the coroutine or while
    *         attaching the resolver.
    */
   template <class...>
      requires(WITH_RESOLVER)
   void operator()(std::unique_ptr<Resolver<T>>&& resolver) noexcept(false);

   /**
    * @brief Get a type-erased awaitable wrapper.
    *
    * @return Reference to a heap-allocated awaitable wrapper.
    * @warning The wrapper is deleted in await_resume.
    *
    * @throws std::bad_alloc When the awaitable wrapper cannot be allocated.
    */
   VPromise::Awaitable& VAwait() noexcept(false) final;

   /**
    * @brief Get the stored exception using an existing lock.
    *
    * @param lock Active lock for thread-safe access.
    *
    * @return Stored exception pointer.
    */
   [[nodiscard]] std::exception_ptr const& GetException(Lock lock) const noexcept;

   /**
    * @brief Register an awaiting coroutine.
    *
    * @param h Awaiting coroutine handle.
    * @param lock Active lock for thread-safe access.
    *
    * @throws std::bad_alloc When storing the awaiter fails.
    */
   void Await(std::coroutine_handle<> h, UniqueLock lock) noexcept(false);

   /**
    * @brief Register an awaiting function.
    *
    * @param fun Awaiting function.
    * @param lock Active lock for thread-safe access.
    *
    * @return ID of the registered function.
    *
    * @throws std::bad_alloc When storing the awaiter fails.
    * @throws std::exception When moving the awaiter function fails.
    */
   std::size_t Await(std::move_only_function<void()> fun, UniqueLock lock) noexcept(false);

   /**
    * @brief Unregister an awaiting function.
    *
    * @param id ID of the registered function.
    * @param lock Active lock for thread-safe access.
    *
    * @return True if the function was unregistered.
    *
    * @throws std::exception When moving the remaining awaiter entries fails while erasing.
    */
   bool UnAwait(std::size_t id, UniqueLock lock) noexcept(false);

   /**
    * @brief Record that the last external handle is gone while this promise is still pending.
    *
    * Wakes any thread parked in WaitAwaited() so helpers that wait for an awaiter cannot block
    * forever when the returned handle is dropped.
    *
    * Reports an error-level diagnostic through `promise::Log` when the promise had never been
    * awaited and is not cancellation-aware, because that almost always means the caller dropped a
    * handle it meant to keep, or forgot `Detach()` for a fire-and-forget chain. The default sink
    * asserts on error-level messages.
    *
    * If the promise is still pending, a registered abandon handler is invoked with
    * `abandoned == true` before this returns. The handler must complete the promise (typically by
    * rejecting it); the destructor waits for completion afterwards. If the promise completed
    * concurrently (or was detached), this is a no-op and the handler is not invoked.
    */
   void Abandon() noexcept;

   /**
    * @brief Explicitly request cancellation of a pending promise.
    *
    * Invokes the registered abandon handler with `abandoned == false` if the promise is not done.
    * Used by wrappers that forward cancellation from an outer promise to an inner operation.
    * If the operation already completed, or if no abandon handler is registered, this is a no-op
    * (the promise is not marked as cancellation-aware). Does not wait for completion.
    */
   void RequestCancel() noexcept;

   /**
    * @brief Keep the promise state alive when its last handle is gone but awaiters remain.
    *
    * @return True when at least one awaiter is registered and the state was pinned; false when
    *         there are no awaiters.
    */
   [[nodiscard]] bool RetainIfAwaited() noexcept;

   /**
    * @brief Install a handler invoked when the last handle is dropped or cancellation is requested.
    *
    * The handler receives `true` when the last owning handle was destroyed while the promise was
    * still pending, and `false` when `WPromise::Cancel()` requested cancellation explicitly.
    *
    * Contract: the handler should cancel the underlying operation and make sure the promise
    * completes (for example by rejecting it), because the dropping destructor waits for
    * completion after the handler returns. It must not throw.
    *
    * A promise with a handler is considered cancellation-aware, so dropping its last handle does
    * not emit the dropped-handle diagnostic.
    *
    * @param handler Callback to invoke on abandonment or cancellation; an empty handler removes it.
    *
    * @throws std::system_error When locking the promise mutex fails.
    */
   void SetAbandonHandler(std::move_only_function<void(bool)> handler) noexcept(false);

   /**
    * @brief Get the number of awaiters currently waiting on this promise.
    *
    * @return Number of awaiters.
    *
    * @throws std::system_error When locking the promise mutex fails.
    */
   [[nodiscard]] std::size_t Awaiters() const noexcept(false);

   /**
    * @brief Get the total number of awaiter registrations on this promise.
    *
    * @return Total number of awaiter registrations.
    */
   [[nodiscard]] std::size_t UseCount() const noexcept;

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
    * @throws std::bad_alloc When allocating the chained promise or its state fails.
    * @throws std::exception Any exception thrown by the continuation, by the awaited operation, or
    * propagated from the stored rejection.
    */
   template <class FUN, class... ARGS>
   [[nodiscard]] constexpr ThenReturn<FUN> Then(FUN&& func, ARGS&&... args) & noexcept(false);

   /**
    * @brief Chain a continuation on an rvalue promise handle.
    *
    * @tparam FUN Type of the continuation function.
    * @tparam ARGS Types of arguments to forward to the continuation.
    *
    * @param self Owning shared pointer to promise details.
    * @param func Continuation to invoke on resolve.
    * @param args Arguments forwarded to the continuation.
    *
    * @return Chained promise.
    * @throws std::bad_alloc When allocating the chained promise or its state fails.
    * @throws std::exception Any exception thrown by the continuation, by the awaited operation, or
    * propagated from the stored rejection.
    */
   template <class FUN, class... ARGS>
   [[nodiscard]] constexpr ThenReturn<FUN>
   Then(std::shared_ptr<Promise>&& self, FUN&& func, ARGS&&... args) && noexcept(false);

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
    * @throws std::bad_alloc When allocating the chained promise or its state fails.
    * @throws std::exception Any exception thrown by the continuation, by the awaited operation, or
    * propagated from the stored rejection.
    */
   template <class FUN, class... ARGS>
   [[nodiscard]] constexpr CatchReturn<T, FUN> Catch(FUN&& func, ARGS&&... args) & noexcept(false);

   /**
    * @brief Chain a rejection continuation on an rvalue promise handle.
    *
    * @tparam FUN Type of the continuation function.
    * @tparam ARGS Types of arguments to forward to the continuation.
    *
    * @param self Owning shared pointer to promise details.
    * @param func Continuation to invoke on rejection.
    * @param args Arguments forwarded to the continuation.
    *
    * @return Chained promise.
    * @throws std::bad_alloc When allocating the chained promise or its state fails.
    * @throws std::exception Any exception thrown by the continuation, by the awaited operation, or
    * propagated from the stored rejection.
    */
   template <class FUN, class... ARGS>
   [[nodiscard]] constexpr CatchReturn<T, FUN>
   Catch(std::shared_ptr<Promise>&& self, FUN&& func, ARGS&&... args) && noexcept(false);

   /**
    * @brief Chain a continuation that runs regardless of outcome.
    *
    * @tparam FUN Type of the continuation function.
    * @tparam ARGS Types of arguments to forward to the continuation.
    *
    * @param func Continuation to invoke after resolve or reject.
    *
    * @return Chained promise.
    * @throws std::bad_alloc When allocating the chained promise or its state fails.
    * @throws std::exception Any exception thrown by the continuation, by the awaited operation, or
    * propagated from the stored rejection.
    */
   template <class FUN, class... ARGS>
   [[nodiscard]] constexpr FinallyReturn<T> Finally(FUN&& func) & noexcept(false);

   /**
    * @brief Chain a finally continuation on an rvalue promise handle.
    *
    * @tparam FUN Type of the continuation function.
    *
    * @param self Owning shared pointer to promise details.
    * @param func Continuation to invoke after resolve or reject.
    *
    * @return Chained promise.
    * @throws std::bad_alloc When allocating the chained promise or its state fails.
    * @throws std::exception Any exception thrown by the continuation, by the awaited operation, or
    * propagated from the stored rejection.
    */
   template <class FUN>
   [[nodiscard]] constexpr FinallyReturn<T>
   Finally(std::shared_ptr<Promise>&& self, FUN&& func) && noexcept(false);

   /**
    * @brief Chain a race continuation on an rvalue promise handle.
    *
    * @tparam FUN Type of the continuation function.
    *
    * @param race_promise Promise to race against.
    * @param resolve Resolver for the race promise.
    * @param reject Rejecter for the race promise.
    *
    * @return Chained promise.
    * @throws std::bad_alloc When registering the race continuation fails.
    * @throws std::exception Any exception thrown while registering or invoking the race
    * continuation.
    */
   template <class T2>
   [[nodiscard]] constexpr WPromise<T2> Race(
     WPromise<T2>&&                      race_promise,
     std::shared_ptr<Resolve<T2>> const& resolve,
     std::shared_ptr<Reject> const&      reject
   ) & noexcept(false);

   /**
    * @brief Chain a race continuation on an rvalue promise handle.
    *
    * @tparam FUN Type of the continuation function.
    *
    * @param self Owning shared pointer to promise details.
    * @param race_promise Promise to race against.
    * @param resolve Resolver for the race promise.
    * @param reject Rejecter for the race promise.
    *
    * @return Chained promise.
    * @throws std::bad_alloc When registering the race continuation fails.
    * @throws std::exception Any exception thrown while registering or invoking the race
    * continuation.
    */
   template <class T2>
   [[nodiscard]] constexpr WPromise<T2> Race(
     std::shared_ptr<Promise>&&          self,
     WPromise<T2>&&                      race_promise,
     std::shared_ptr<Resolve<T2>> const& resolve,
     std::shared_ptr<Reject> const&      reject
   ) && noexcept(false);

public:
   /**
    * @brief Create a resolved promise without starting a coroutine.
    *
    * @tparam ARGS Types of arguments to forward to the resolver.
    *
    * @param args Constructor args for the resolved value (if any).
    *
    * @return Resolved promise.
    * @throws std::bad_alloc When allocating the promise state or handles fails.
    */
   static constexpr std::
     tuple<details::WPromise<T>, std::shared_ptr<Resolve<T>>, std::shared_ptr<Reject>>
     Create() noexcept(false);

   /**
    * @brief Create a resolved promise without starting a coroutine.
    *
    * @tparam ARGS Types of arguments to forward to the resolver.
    *
    * @param args Constructor args for the resolved value (if any).
    *
    * @return Resolved promise.
    * @throws std::bad_alloc When allocating the promise state or handles fails.
    * @throws std::exception Any exception thrown while constructing the resolved value or while
    * running resolution callbacks.
    * @throws std::bad_alloc When allocating the promise state or handles fails.
    * @throws std::exception Any exception thrown while constructing the resolved value or while
    * running resolution callbacks.
    */
   template <class... ARGS>
   static constexpr WPromise<T> Resolve(ARGS&&... args) noexcept(false);

   /**
    * @brief Create a rejected promise without starting a coroutine.
    *
    * @tparam ARGS Types of arguments to forward to the resolver.
    *
    * @param args Constructor args for the rejection value (if any).
    *
    * @return Rejected promise.
    * @throws std::bad_alloc When allocating the promise state, exception, or handles fails.
    * @throws std::exception Any exception thrown while constructing the rejection exception or
    * while running rejection callbacks.
    * @throws std::bad_alloc When allocating the promise state, exception, or handles fails.
    * @throws std::exception Any exception thrown while constructing the rejection exception or
    * while running rejection callbacks.
    */
   template <class... ARGS>
   static constexpr WPromise<T> Reject(ARGS&&... args) noexcept(false);

   /**
    * @brief Create a rejected promise without starting a coroutine.
    *
    * @tparam EXCEPTION Type of the exception to reject with.
    * @tparam ARGS Types of arguments to forward to the resolver.
    *
    * @param args Constructor args for the rejection value (if any).
    *
    * @return Rejected promise.
    * @throws std::bad_alloc When allocating the promise state, exception, or handles fails.
    * @throws std::exception Any exception thrown while constructing the rejection exception or
    * running rejection callbacks.
    */
   template <class EXCEPTION, class... ARGS>
   static constexpr WPromise<T> Reject(ARGS&&... args) noexcept(false);

   /**
    * @brief Create a promise from a callable and optional resolver.
    **
    * @tparam RPROMISE Boolean flag indicating whether to return a tuple with resolver and
    *           rejector.
    * @tparam FUN Type of the callable.
    * @tparam ARGS Types of arguments to forward to the callable.
    **
    * @param func Callable used to produce the promise.
    * @param args Arguments forwarded to the callable.
    *
    * @return Promise or tuple when RPROMISE is true.
    * @throws std::bad_alloc When allocating the promise state, callable, or handles fails.
    * @throws std::exception Any exception thrown by the callable or its arguments.
    */
   template <bool RPROMISE, class FUN, class... ARGS>
#if defined(__clang__)
   __attribute__((no_sanitize("address")))
#endif
   static constexpr std::conditional_t<
     RPROMISE,
     std::tuple<
       details::WPromise<T>,
       std::shared_ptr<promise::Resolve<T>>,
       std::shared_ptr<promise::Reject>>,
     details::WPromise<T>> Create(FUN&& func, ARGS&&... args) noexcept(false);

   /**
    * @brief Check whether this state is an unstarted coroutine object.
    *
    * A coroutine object returned by calling a coroutine function is suspended at its initial
    * suspend point and has no resolver attached yet. Any promise handle created by the library
    * owns a resolver.
    *
    * @return True when the coroutine needs a resolver to be attached and must be started.
    */
   [[nodiscard]] bool NeedsStart() const noexcept;

   /**
    * @brief Attach a resolver to an unstarted coroutine object and resume it.
    *
    * Used when a coroutine object obtained by calling a coroutine function directly is awaited:
    * no factory attached a resolver yet, so one is created here before resuming.
    * @throws std::bad_alloc When allocating the resolver for a directly called coroutine fails.
    * @throws std::exception Any exception propagated while resuming the coroutine.
    */
   void EnsureStarted() noexcept(false);

   /**
    * @brief Attach a resolver and the owning callable to an unstarted coroutine then resume it.
    *
    * @param resolver Resolver driving the promise.
    * @param function Callable owning the coroutine frame.
    * @throws std::bad_alloc When attaching the resolver fails.
    * @throws std::exception Any exception propagated while resuming the coroutine.
    */
   void AttachAndStart(
     std::shared_ptr<Resolver<T>> resolver,
     std::unique_ptr<Function>    function
   ) noexcept(false);

private:
   /**
    * @brief Create a promise from a callable and optional resolver.
    **
    * @tparam RPROMISE Boolean flag indicating whether to return a tuple with resolver and
    *           rejector.
    * @tparam FUN Type of the callable.
    * @tparam ARGS Types of arguments to forward to the callable.
    **
    * @param func Callable used to produce the promise.
    * @param args Arguments forwarded to the callable.
    *
    * @return Promise or tuple when RPROMISE is true.
    * @throws std::bad_alloc When allocating the promise state, callable, or handles fails.
    * @throws std::exception Any exception thrown by the callable or its arguments.
    */
   template <bool RPROMISE, class FUN, class... ARGS>
#if defined(__clang__)
   __attribute__((no_sanitize("address")))
#endif
   static constexpr std::conditional_t<
     RPROMISE,
     std::tuple<
       details::WPromise<T>,
       std::shared_ptr<promise::Resolve<T>>,
       std::shared_ptr<promise::Reject>>,
     details::WPromise<T>> CreateImpl(FUN&& func, ARGS&&... args) noexcept(false);

   /** @brief Invoke a Then continuation when the promise is already done. */
   template <class FUN, class... ARGS>
   constexpr ThenReturn<FUN>
   ThenDone(FUN&& func, std::shared_lock<std::shared_mutex>& lock, ARGS&&... args) noexcept(false);

   /** @brief Invoke a promise-returning Then continuation when the promise is already done. */
   template <class FUN, class... ARGS>
   constexpr ThenReturn<FUN> ThenDonePromise(
     FUN&&                                func,
     std::shared_lock<std::shared_mutex>& lock,
     ARGS&&... args
   ) noexcept(false);

   /** @brief Invoke a value-returning Then continuation when the promise is already done. */
   template <class FUN, class... ARGS>
   constexpr ThenReturn<FUN> ThenDoneFunction(
     FUN&&                                func,
     std::shared_lock<std::shared_mutex>& lock,
     ARGS&&... args
   ) noexcept(false);

   /** @brief Call a continuation and wrap its outcome into a resolved or rejected promise. */
   template <class T2, class FUN, class... CALLARGS>
   static constexpr details::WPromise<T2>
   InvokeThenResolved(FUN& func, CALLARGS&&... callargs) noexcept(false);

   /** @brief Register a promise-returning Then continuation on a pending promise. */
   template <class FUN, class... ARGS>
   constexpr ThenReturn<FUN>
   ThenPendingPromise(FUN&& func, UniqueLock ulock, ARGS&&... args) noexcept(false);

   /** @brief Invoke a promise-returning Then continuation under a fresh shared lock. */
   template <class T2, class FUN, class... ARGS>
   constexpr details::WPromise<T2> ResolveThenPromise(FUN& func, ARGS&&... args) noexcept(false);

   /** @brief Forward the result of a promise-returning Then continuation to resolve/reject. */
   template <class T2>
   static constexpr void ChainThenPromise(
     details::WPromise<T2>&&               promise,
     std::shared_ptr<promise::Resolve<T2>> resolve,
     std::shared_ptr<promise::Reject>      reject
   ) noexcept(false);

   /** @brief Register a value-returning Then continuation on a pending promise. */
   template <class FUN, class... ARGS>
   constexpr ThenReturn<FUN>
   ThenPendingFunction(FUN&& func, UniqueLock ulock, ARGS&&... args) noexcept(false);

   /** @brief Invoke a value-returning Then continuation while holding the read lock. */
   template <class T2, class FUN, class... ARGS>
   constexpr void ExecuteThenPending(
     FUN&                                 func,
     promise::Resolve<T2>&                resolve,
     promise::Reject&                     reject,
     std::shared_lock<std::shared_mutex>& lock,
     ARGS&&... args
   ) noexcept(false);

   /** @brief Call a continuation and forward its outcome to the supplied resolve/reject handles. */
   template <class T2, class FUN, class... CALLARGS>
   static constexpr void InvokeThenContinuation(
     FUN&                  func,
     promise::Resolve<T2>& resolve,
     CALLARGS&&... callargs
   ) noexcept(false);

   /** @brief Read a fulfilled promise's value or synthesize the Catch continuation result. */
   template <class T2>
   constexpr auto CatchApplyValue(std::shared_lock<std::shared_mutex>& lock) noexcept(false)
     -> std::conditional_t<
       std::is_void_v<T>,
       std::conditional_t<std::is_void_v<T2>, void, std::optional<T2>>,
       cref_or_void_t<T>>;

   /** @brief Invoke a Catch continuation with the extracted exception argument. */
   template <class T2, class FUN, class EX, class... ARGS>
   static constexpr auto CatchInvoke(FUN& func, EX const& ex, ARGS&&... args) noexcept(false);

   /** @brief Invoke a Catch continuation whose exception parameter is a typed reference. */
   template <class T2, class EXCEPTION, class FUN, class... ARGS>
   static constexpr auto
   CatchApplyTypedException(FUN& func, EXCEPTION const& ex, ARGS&&... args) noexcept(false);

   /** @brief Unwrap std::exception_ptr or match it against the continuation's parameter type. */
   template <class T2, class EXCEPTION, class FUN, class... ARGS>
   static constexpr auto CatchApplyException(
     FUN&                      func,
     std::exception_ptr const& exception,
     ARGS&&... args
   ) noexcept(false);

   /** @brief Chain a promise-returning Catch continuation result to the outer resolver. */
   template <class T2, class RESOLVE>
   static constexpr auto
   CatchResolveResult(details::WPromise<T2>&& promise, RESOLVE resolve) noexcept(false);

   /** @brief Resolve the outer promise from a Catch continuation result. */
   template <class T2, class EXCEPTION, class FUN, class... ARGS>
   constexpr void CatchResolveException(
     FUN&                                             func,
     promise::Resolve<return_t<CatchReturn<T, FUN>>>& resolve,
     std::exception_ptr const&                        exception,
     ARGS&&... args
   ) noexcept(false);

   /** @brief Resolve the outer promise with the value of a fulfilled promise. */
   template <class T2, class RESOLVE>
   constexpr void
   CatchResolveValue(std::shared_lock<std::shared_mutex>& lock, RESOLVE& resolve) noexcept(false);

   /** @brief Handle a Catch continuation when the promise was rejected. */
   template <class T2, class EXCEPTION, class FUN, class... ARGS>
   constexpr void CatchHandleException(
     FUN&                                                             func,
     std::shared_ptr<promise::Resolve<return_t<CatchReturn<T, FUN>>>> resolve,
     std::shared_ptr<promise::Reject> const&                          reject,
     std::exception_ptr const&                                        exception,
     ARGS&&... args
   ) noexcept(false);

   /** @brief Handle a Catch continuation when the promise was resolved. */
   template <class T2, class RESOLVE>
   constexpr void
   CatchHandleValue(std::shared_lock<std::shared_mutex>& lock, RESOLVE& resolve) noexcept(false);

   /** @brief Run a Catch continuation on a done promise, rejecting on unexpected exceptions. */
   template <class T2, class EXCEPTION, class FUN, class... ARGS>
   constexpr void CatchExecute(
     FUN&                                                             func,
     std::shared_ptr<promise::Resolve<return_t<CatchReturn<T, FUN>>>> resolve,
     std::shared_ptr<promise::Reject> const&                          reject,
     std::shared_lock<std::shared_mutex>&                             lock,
     ARGS&&... args
   ) noexcept(false);

   /** @brief Apply a Finally continuation to the resolved value. */
   template <class FUN, class... VALUE>
   static constexpr void FinallyApplyValue(
     FUN&&                                func,
     std::shared_ptr<promise::Resolve<T>> resolve,
     std::shared_ptr<promise::Reject>     reject,
     VALUE&&... value
   ) noexcept(false);

   /** @brief Chain a promise-returning Finally continuation to the outer resolver. */
   template <class FUN, class... VALUE>
   static constexpr void FinallyChainPromise(
     FUN&&                                   func,
     std::shared_ptr<promise::Resolve<T>>    resolve,
     std::shared_ptr<promise::Reject> const& reject,
     VALUE&&... value
   ) noexcept(false);

   /** @brief Invoke a value-returning Finally continuation and forward its outcome. */
   template <class FUN, class... VALUE>
   static constexpr void FinallyInvokeFunction(
     FUN&                 func,
     promise::Resolve<T>& resolve,
     promise::Reject&     reject,
     VALUE&&... value
   ) noexcept(false);

   /** @brief Apply a Finally continuation to a rejection. */
   template <class FUN>
   static constexpr void FinallyApplyException(
     FUN&&                                   func,
     std::shared_ptr<promise::Reject> const& reject,
     std::exception_ptr                      exception
   ) noexcept(false);

   /** @brief Register a Finally continuation on a pending promise. */
   template <class FUN>
   constexpr void FinallyPending(
     FUN&&                                func,
     std::shared_ptr<promise::Resolve<T>> resolve,
     std::shared_ptr<promise::Reject>     reject,
     UniqueLock                           ulock
   ) noexcept(false);

   /** @brief Execute a registered Finally continuation. */
   template <class FUN>
   constexpr void FinallyExecute(
     FUN&&                                func,
     std::shared_ptr<promise::Resolve<T>> resolve,
     std::shared_ptr<promise::Reject>     reject
   ) noexcept(false);

   /** @brief Invoke a callable with the resolver/rejector arguments its signature expects. */
   template <class FUN, class... ARGS>
   static constexpr auto InvokeWithResolvers(
     FUN&                 func,
     promise::Resolve<T>& resolve,
     promise::Reject&     reject,
     ARGS&&... args
   ) noexcept(false);

   /** @brief Calling convention expected by a callable: 0 = plain, 1 = resolver, 2 =
    * resolver+rejector. */
   template <class TUPLE>
   static constexpr int InvocationMode() noexcept;

   /** @brief Whether the coroutine returned by a wrapped callable needs a resolver attached. */
   template <class DETAILS>
   static constexpr bool NeedsStart(DETAILS const& details) noexcept;

   /** @brief Attach a resolver and the callable owner to an unstarted coroutine and start it. */
   template <class DETAILS>
   static constexpr void AttachAndStartCoroutine(
     DETAILS&                     details,
     std::shared_ptr<Resolver<T>> resolver,
     std::unique_ptr<Function>    function
   ) noexcept(false);

   std::atomic<std::size_t> use_count_{0};
   struct AwaitFunction {
      mutable std::move_only_function<void()> func_;
      std::size_t                             id_{0};
   };
   using Awaiter = std::variant<std::coroutine_handle<>, AwaitFunction>;

   std::unique_ptr<Function>           function_{nullptr};
   std::vector<Awaiter>                awaiters_{};
   std::move_only_function<void(bool)> abandon_handler_{};

   friend Handle<T, WITH_RESOLVER>;

   /** @brief Grants the enclosing IPromise<T, WITH_RESOLVER> access to PromiseType's private
    * members.
    *
    * @warning For testing purposes only - this is not intended for general use.
    */
   friend struct ::promise::Test;
};
}  // namespace promise::details
