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

#include "../core/Promise.h"
#include "../core/concepts.inl"

#include <exception>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>

namespace promise::details {

// Free helpers used by the promise chaining implementation.

template <class T2, class FUN, class... CALLARGS>
constexpr details::WPromise<T2>
InvokeThenResolved(FUN& func, CALLARGS&&... callargs) noexcept(false) {
   try {
      if constexpr (std::is_void_v<T2>) {
         func(std::forward<CALLARGS>(callargs)...);
         return details::WPromise<T2>::Resolve();
      } else {
         return details::WPromise<T2>::Resolve(func(std::forward<CALLARGS>(callargs)...));
      }
   } catch (...) {
      return details::WPromise<T2>::Reject(std::current_exception());  // GCOVR_EXCL_BR_LINE
   }
}

template <class T2>
void
ChainThenPromise(
  details::WPromise<T2>&&               promise,
  std::shared_ptr<promise::Resolve<T2>> resolve,
  std::shared_ptr<promise::Reject>      reject
) noexcept(false) {
   if constexpr (std::is_void_v<T2>) {
      std::move(promise)
        .Then([resolve = std::move(resolve)]() constexpr {
           (*resolve)();
        })
        .Catch([reject = std::move(reject)](std::exception_ptr exception) {
           (*reject)(std::move(exception));
        })
        .Detach();
   } else {
      std::move(promise)
        .Then([resolve = std::move(resolve)](T2 const& value) constexpr {
           (*resolve)(value);
        })
        .Catch([reject = std::move(reject)](std::exception_ptr exception) {
           (*reject)(std::move(exception));
        })
        .Detach();
   }
}

template <class T2, class FUN, class... CALLARGS>
constexpr void
InvokeThenContinuation(FUN& func, promise::Resolve<T2>& resolve, CALLARGS&&... callargs) noexcept(
  false
) {
   if constexpr (std::is_void_v<T2>) {
      func(std::forward<CALLARGS>(callargs)...);  // GCOVR_EXCL_BR_LINE
      resolve();                                  // GCOVR_EXCL_BR_LINE
   } else {
      resolve(func(std::forward<CALLARGS>(callargs)...));  // GCOVR_EXCL_BR_LINE
   }
}

template <class T, bool WITH_RESOLVER>
template <class FUN, class... ARGS>
constexpr ThenReturn<FUN>
Promise<T, WITH_RESOLVER>::ThenDone(
  FUN&&                                func,
  std::shared_lock<std::shared_mutex>& lock,
  ARGS&&... args
) noexcept(false) {
   if constexpr (IS_PROMISE_FUNCTION<FUN>) {
      return this->ThenDonePromise(std::forward<FUN>(func), lock, std::forward<ARGS>(args)...);
   } else {
      return this->ThenDoneFunction(std::forward<FUN>(func), lock, std::forward<ARGS>(args)...);
   }
}

template <class T, bool WITH_RESOLVER>
template <class FUN, class... ARGS>
constexpr ThenReturn<FUN>
Promise<T, WITH_RESOLVER>::ThenDonePromise(
  FUN&&                                func,
  std::shared_lock<std::shared_mutex>& lock,
  ARGS&&... args
) noexcept(false) {
   using T2 = return_t<return_t<FUN>>;

   auto const& exception = this->GetException(lock);
   if (exception) {
      lock.unlock();
      return details::WPromise<T2>::Reject(exception);
   }

   if constexpr (IS_VOID) {
      lock.unlock();
      return ::MakePromise(std::move(func), std::forward<ARGS>(args)...);
   } else {
      auto const& value = this->GetValue(lock);
      lock.unlock();
      return ::MakePromise(std::move(func), value, std::forward<ARGS>(args)...);
   }
}

template <class T, bool WITH_RESOLVER>
template <class FUN, class... ARGS>
constexpr ThenReturn<FUN>
Promise<T, WITH_RESOLVER>::ThenDoneFunction(
  FUN&&                                func,
  std::shared_lock<std::shared_mutex>& lock,
  ARGS&&... args
) noexcept(false) {
   using T2 = return_t<FUN>;

   auto const& exception = this->GetException(lock);
   if (exception) {
      lock.unlock();
      return details::WPromise<T2>::Reject(exception);
   }

   if constexpr (IS_VOID) {
      lock.unlock();
      return InvokeThenResolved<T2>(func, std::forward<ARGS>(args)...);
   } else {
      auto const& value = this->GetValue(lock);
      lock.unlock();
      return InvokeThenResolved<T2>(func, value, std::forward<ARGS>(args)...);
   }
}

template <class T, bool WITH_RESOLVER>
template <class FUN, class... ARGS>
constexpr ThenReturn<FUN>
Promise<T, WITH_RESOLVER>::ThenPendingPromise(
  FUN&&      func,
  UniqueLock ulock,
  ARGS&&... args
) noexcept(false) {
   using T2 = return_t<return_t<FUN>>;

   auto [promise, resolve, reject] = promise::Create<T2>();
   this->Await(
     [this,  // GCOVR_EXCL_BR_LINE
      func     = std::forward<FUN>(func),
      resolve  = std::move(resolve),
      reject   = std::move(reject),
      ... args = std::forward<ARGS>(args)] mutable constexpr {
        auto inner = this->template ResolveThenPromise<T2>(func, std::forward<ARGS>(args)...);
        ChainThenPromise<T2>(std::move(inner), std::move(resolve), std::move(reject));
     },
     ulock
   );
   return std::move(promise);
}

template <class T, bool WITH_RESOLVER>
template <class T2, class FUN, class... ARGS>
constexpr details::WPromise<T2>
Promise<T, WITH_RESOLVER>::ResolveThenPromise(FUN& func, ARGS&&... args) noexcept(false) {
   std::shared_lock lock{this->mutex_};
   auto const&      exception = this->GetException(lock);
   if (exception) {
      lock.unlock();
      return details::WPromise<T2>::Reject(exception);
   }

   if constexpr (IS_VOID) {
      lock.unlock();
      return ::MakePromise(std::move(func), std::forward<ARGS>(args)...);
   } else {
      auto const& value = this->GetValue(lock);
      lock.unlock();
      return ::MakePromise(std::move(func), value, std::forward<ARGS>(args)...);
   }
}

template <class T, bool WITH_RESOLVER>
template <class FUN, class... ARGS>
constexpr ThenReturn<FUN>
Promise<T, WITH_RESOLVER>::ThenPendingFunction(
  FUN&&      func,
  UniqueLock ulock,
  ARGS&&... args
) noexcept(false) {
   using T2 = return_t<FUN>;

   auto [promise, resolve, reject] = promise::Create<T2>();
   this->Await(
     [this,  // GCOVR_EXCL_BR_LINE
      func     = std::forward<FUN>(func),
      resolve  = std::move(resolve),
      reject   = std::move(reject),
      ... args = std::forward<ARGS>(args)] mutable constexpr {
        try {
           std::shared_lock lock{this->mutex_};
           this->template ExecuteThenPending<T2>(
             func, *resolve, *reject, lock, std::forward<ARGS>(args)...
           );
        } catch (...) {
           (*reject)(std::current_exception());  // GCOVR_EXCL_BR_LINE
        }
     },
     ulock
   );
   return std::move(promise);
}

template <class T, bool WITH_RESOLVER>
template <class T2, class FUN, class... ARGS>
constexpr void
Promise<T, WITH_RESOLVER>::ExecuteThenPending(
  FUN&                                 func,
  promise::Resolve<T2>&                resolve,
  promise::Reject&                     reject,
  std::shared_lock<std::shared_mutex>& lock,
  ARGS&&... args
) noexcept(false) {
   auto const& exception = this->GetException(lock);
   if (exception) {
      lock.unlock();
      reject(exception);
      return;
   }

   if constexpr (IS_VOID) {
      lock.unlock();
      InvokeThenContinuation<T2>(func, resolve, std::forward<ARGS>(args)...);
   } else {
      auto const& value = this->GetValue(lock);
      lock.unlock();
      InvokeThenContinuation<T2>(func, resolve, value, std::forward<ARGS>(args)...);
   }
}

template <class T, bool WITH_RESOLVER>
template <class T2>
constexpr auto
Promise<T, WITH_RESOLVER>::CatchApplyValue(std::shared_lock<std::shared_mutex>& lock) noexcept(
  false
)
  -> std::conditional_t<
    std::is_void_v<T>,
    std::conditional_t<std::is_void_v<T2>, void, std::optional<T2>>,
    cref_or_void_t<T>> {
   if constexpr (std::is_void_v<T>) {
      (void)this;
      lock.unlock();

      if constexpr (!std::is_void_v<T2>) {
         return std::optional<T2>{};
      }
   } else {
      auto const& value = this->GetValue(lock);
      lock.unlock();
      return value;
   }
}

template <class T, class T2, class FUN, class EX, class... ARGS>
constexpr auto
CatchInvoke(FUN& func, EX const& ex, ARGS&&... args) noexcept(false) {
   if constexpr (IS_PROMISE_FUNCTION<FUN>) {
      return ::MakePromise(std::move(func), ex, std::forward<ARGS>(args)...);
   } else if constexpr (std::is_void_v<T2>) {
      func(ex, std::forward<ARGS>(args)...);
      if constexpr (!std::is_void_v<T>) {
         return std::optional<T>{};
      }
   } else {
      return func(ex, std::forward<ARGS>(args)...);  // GCOVR_EXCL_BR_LINE
   }
}

template <class T, class T2, class EXCEPTION, class FUN, class... ARGS>
constexpr auto
CatchApplyTypedException(FUN& func, EXCEPTION const& ex, ARGS&&... args) noexcept(false) {
   if constexpr (IS_PROMISE_FUNCTION<FUN> && std::is_lvalue_reference_v<EXCEPTION>) {
      // Copy exception to avoid dangling reference if func captures it by reference and is called
      // after this scope
      using invoke_promise_t = std::invoke_result_t<FUN&, EXCEPTION const&>;
      using invoke_value_t   = return_t<invoke_promise_t>;

      return ::MakePromise(
        [ex,  // GCOVR_EXCL_BR_LINE
         func     = std::move(func),
         ... args = std::forward<ARGS>(args)]() mutable -> details::WPromise<invoke_value_t> {
           co_return co_await func(ex, std::forward<ARGS>(args)...);
        }
      );
   } else {
      return CatchInvoke<T, T2>(func, ex, std::forward<ARGS>(args)...);
   }
}

template <class T, class T2, class EXCEPTION, class FUN, class... ARGS>
constexpr auto
CatchApplyException(FUN& func, std::exception_ptr const& exception, ARGS&&... args) noexcept(
  false
) {
   static constexpr bool IS_EXC_PTR =
     std::is_same_v<std::remove_cvref_t<EXCEPTION>, std::exception_ptr>;

   if constexpr (IS_EXC_PTR) {
      return CatchInvoke<T, T2>(func, exception, std::forward<ARGS>(args)...);
   } else {
      try {
         std::rethrow_exception(exception);
      } catch (EXCEPTION const& ex) {
         return CatchApplyTypedException<T, T2, EXCEPTION>(func, ex, std::forward<ARGS>(args)...);
      }
   }
}

template <class T, class T2, class RESOLVE>
constexpr auto
CatchResolveResult(details::WPromise<T2>&& promise, RESOLVE resolve) noexcept(false) {
   if constexpr (std::is_void_v<T2>) {
      if constexpr (std::is_void_v<T>) {
         return std::move(promise).Then([resolve = std::move(resolve)]() constexpr {
            (*resolve)();
         });
      } else {
         return std::move(promise).Then([resolve = std::move(resolve)]() constexpr {
            (*resolve)(std::nullopt);
         });
      }
   } else {
      return std::move(promise).Then([resolve = std::move(resolve)](T2 const& value) constexpr {
         (*resolve)(value);
      });
   }
}

template <class T, bool WITH_RESOLVER>
template <class T2, class EXCEPTION, class FUN, class... ARGS>
constexpr void
Promise<T, WITH_RESOLVER>::CatchResolveException(
  FUN&                                             func,
  promise::Resolve<return_t<CatchReturn<T, FUN>>>& resolve,
  std::exception_ptr const&                        exception,
  ARGS&&... args
) noexcept(false) {
   if constexpr (
     std::is_void_v<decltype(CatchApplyException<T, T2, EXCEPTION>(
       func, exception, std::forward<ARGS>(args)...
     ))>
   ) {
      CatchApplyException<T, T2, EXCEPTION>(func, exception, std::forward<ARGS>(args)...);
      resolve();
   } else {
      resolve(CatchApplyException<T, T2, EXCEPTION>(func, exception, std::forward<ARGS>(args)...));
   }
}

template <class T, bool WITH_RESOLVER>
template <class T2, class RESOLVE>
constexpr void
Promise<T, WITH_RESOLVER>::CatchResolveValue(
  std::shared_lock<std::shared_mutex>& lock,
  RESOLVE&                             resolve
) noexcept(false) {
   if constexpr (std::is_void_v<decltype(this->template CatchApplyValue<T2>(lock))>) {
      this->template CatchApplyValue<T2>(lock);
      resolve();
   } else {
      resolve(this->template CatchApplyValue<T2>(lock));
   }
}

template <class T, bool WITH_RESOLVER>
template <class T2, class EXCEPTION, class FUN, class... ARGS>
void
Promise<T, WITH_RESOLVER>::CatchHandleException(
  FUN&                                                             func,
  std::shared_ptr<promise::Resolve<return_t<CatchReturn<T, FUN>>>> resolve,
  std::shared_ptr<promise::Reject> const&                          reject,
  std::exception_ptr const&                                        exception,
  ARGS&&... args
) noexcept(false) {
   if constexpr (IS_PROMISE_FUNCTION<FUN>) {
      CatchResolveResult<T, T2>(
        CatchApplyException<T, T2, EXCEPTION>(func, exception, std::forward<ARGS>(args)...),
        std::move(resolve)
      )
        .Catch([reject](std::exception_ptr ex) {
           (*reject)(std::move(ex));
        })
        .Detach();
   } else {
      this->template CatchResolveException<T2, EXCEPTION>(
        func, *resolve, exception, std::forward<ARGS>(args)...
      );
   }
}

template <class T, bool WITH_RESOLVER>
template <class T2, class RESOLVE>
constexpr void
Promise<T, WITH_RESOLVER>::CatchHandleValue(
  std::shared_lock<std::shared_mutex>& lock,
  RESOLVE&                             resolve
) noexcept(false) {
   this->template CatchResolveValue<T2>(lock, resolve);
}

template <class T, bool WITH_RESOLVER>
template <class T2, class EXCEPTION, class FUN, class... ARGS>
void
Promise<T, WITH_RESOLVER>::CatchExecute(
  FUN&                                                             func,
  std::shared_ptr<promise::Resolve<return_t<CatchReturn<T, FUN>>>> resolve,
  std::shared_ptr<promise::Reject> const&                          reject,
  std::shared_lock<std::shared_mutex>&                             lock,
  ARGS&&... args
) noexcept(false) {
   try {
      auto const& exception = this->GetException(lock);
      if (exception) {
         lock.unlock();
         this->template CatchHandleException<T2, EXCEPTION>(
           func, std::move(resolve), reject, exception, std::forward<ARGS>(args)...
         );
      } else {
         this->template CatchHandleValue<T2>(lock, *resolve);
      }
   } catch (...) {
      if (lock.owns_lock()) {  // GCOVR_EXCL_BR_LINE
         lock.unlock();        // GCOVR_EXCL_LINE
      }

      (*reject)(std::current_exception());  // GCOVR_EXCL_BR_LINE
   }
}

template <class T, class FUN, class... VALUE>
void
FinallyChainPromise(
  FUN&&                                   func,
  std::shared_ptr<promise::Resolve<T>>    resolve,
  std::shared_ptr<promise::Reject> const& reject,
  VALUE&&... value
) noexcept(false) {
   if constexpr (std::is_void_v<T>) {
      ::MakePromise(std::forward<FUN>(func))
        .Then([resolve = std::move(resolve)]() constexpr {
           (*resolve)();
        })
        .Catch([reject](std::exception_ptr exception) {
           (*reject)(std::move(exception));
        })
        .Detach();
   } else {
      static_assert(sizeof...(value) == 1);

      ::MakePromise(std::forward<FUN>(func))
        .Then([resolve   = std::move(resolve),  // GCOVR_EXCL_BR_LINE
               ... value = std::forward<VALUE>(value)]() constexpr {
           (*resolve)(value...);
        })
        .Catch([reject](std::exception_ptr exception) {
           (*reject)(std::move(exception));
        })
        .Detach();
   }
}

template <class T, class FUN, class... VALUE>
constexpr void
FinallyInvokeFunction(
  FUN&                 func,
  promise::Resolve<T>& resolve,
  promise::Reject&     reject,
  VALUE&&... value
) noexcept(false) {
   try {
      if constexpr (std::is_void_v<T>) {
         func();
         resolve();
      } else {
         func();
         resolve(std::get<0>(std::tuple{std::forward<VALUE>(value)...}));
      }
   } catch (...) {
      reject(std::current_exception());  // GCOVR_EXCL_BR_LINE
   }
}

template <class T, class FUN, class... VALUE>
void
FinallyApplyValue(
  FUN&&                                func,
  std::shared_ptr<promise::Resolve<T>> resolve,
  std::shared_ptr<promise::Reject>     reject,
  VALUE&&... value
) noexcept(false) {
   static_assert(sizeof...(value) == (std::is_void_v<T> ? 0 : 1));

   if constexpr (IS_PROMISE_FUNCTION<FUN>) {
      FinallyChainPromise<T>(
        std::forward<FUN>(func),
        std::move(resolve),
        std::move(reject),
        std::forward<VALUE>(value)...
      );
   } else {
      FinallyInvokeFunction<T>(func, *resolve, *reject, std::forward<VALUE>(value)...);
   }
}

template <class FUN>
void
FinallyApplyException(
  FUN&&                                   func,
  std::shared_ptr<promise::Reject> const& reject,
  std::exception_ptr                      exception
) noexcept(false) {
   if constexpr (IS_PROMISE_FUNCTION<FUN>) {
      ::MakePromise(std::forward<FUN>(func))
        .Then([reject, exception = std::move(exception)]() constexpr {  // GCOVR_EXCL_BR_LINE
           (*reject)(std::move(exception));
        })
        .Catch([reject](std::exception_ptr ex) {
           (*reject)(std::move(ex));
        })
        .Detach();
   } else {
      try {
         func();
         (*reject)(std::move(exception));
      } catch (...) {
         (*reject)(std::current_exception());
      }
   }
}

template <class T, bool WITH_RESOLVER>
template <class FUN>
void
Promise<T, WITH_RESOLVER>::FinallyPending(
  FUN&&                                func,
  std::shared_ptr<promise::Resolve<T>> resolve,
  std::shared_ptr<promise::Reject>     reject,
  UniqueLock                           ulock
) noexcept(false) {
   this->Await(
     [this,  // GCOVR_EXCL_BR_LINE
      resolve = std::move(resolve),
      reject  = std::move(reject),
      func    = std::forward<FUN>(func)]() mutable constexpr {
        this->FinallyExecute(std::move(func), std::move(resolve), std::move(reject));
     },
     ulock
   );
}

template <class T, bool WITH_RESOLVER>
template <class FUN>
void
Promise<T, WITH_RESOLVER>::FinallyExecute(
  FUN&&                                func,
  std::shared_ptr<promise::Resolve<T>> resolve,
  std::shared_ptr<promise::Reject>     reject
) noexcept(false) {
   std::shared_lock lock{this->mutex_};
   auto const&      exception = this->GetException(lock);
#ifndef NO_COVERAGE
   try {
#endif
      if (exception) {
         lock.unlock();
         FinallyApplyException(std::move(func), reject, exception);
      } else if constexpr (IS_VOID) {
         lock.unlock();
         FinallyApplyValue<T>(std::move(func), std::move(resolve), std::move(reject));
      } else {
         auto const& value = this->GetValue(lock);
         lock.unlock();
         FinallyApplyValue<T>(std::move(func), std::move(resolve), std::move(reject), value);
      }
#ifndef NO_COVERAGE
   } catch (...) {  // GCOVR_EXCL_LINE
      assert(
        false
        && "This shall not throw since we're already handling "
           "exceptions, but just in "
           "case..."
      );

      if (lock.owns_lock()) {
         lock.unlock();
      }

      (*reject)(std::current_exception());
   }
#endif
}

template <class TUPLE>
constexpr int
InvocationMode() noexcept {
   if constexpr (std::tuple_size_v<TUPLE> == 0) {
      return 0;
   } else if constexpr (!IS_RESOLVER<std::tuple_element_t<0, TUPLE>>) {
      return 0;
   } else if constexpr (std::tuple_size_v<TUPLE> == 1) {
      return 1;
   } else if constexpr (IS_REJECTOR<std::tuple_element_t<1, TUPLE>>) {
      return 2;
   } else {
      return 1;
   }
}

template <class T, class FUN, class... ARGS>
constexpr auto
InvokeWithResolvers(
  FUN&                 func,
  promise::Resolve<T>& resolve,
  promise::Reject&     reject,
  ARGS&&... args
) noexcept(false) {
   constexpr int MODE = InvocationMode<all_args_t<FUN>>();
   if constexpr (MODE == 2) {
      return func(resolve, reject, std::forward<ARGS>(args)...);
   } else if constexpr (MODE == 1) {
      return func(resolve, std::forward<ARGS>(args)...);
   } else {
      return func(std::forward<ARGS>(args)...);
   }
}

template <class DETAILS>
constexpr bool
NeedsCoroutineStart(DETAILS const& details) noexcept {
   return std::visit(
     [](auto const& state) constexpr {
        return state && state->NeedsStart();
     },
     details
   );
}

template <class T, class DETAILS>
constexpr void
AttachAndStartCoroutine(
  DETAILS&                     details,
  std::shared_ptr<Resolver<T>> resolver,
  std::unique_ptr<Function>    function
) noexcept(false) {
   std::visit(
     [&resolver, &function](auto const& state) constexpr {
        if (state) {
           state->AttachAndStart(std::move(resolver), std::move(function));
        }
     },
     details
   );
}

}  // namespace promise::details
