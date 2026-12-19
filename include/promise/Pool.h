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
#include "utils/Concepts.h"

#include <utils/Pool.h>
#include <functional>
#include <optional>
#include <type_traits>
#include <utility>
#include <chrono>
#include <variant>

namespace promise {

using namespace std::chrono;

/** @brief A thread pool that allows dispatching functions to be executed asynchronously, returning
 * promises for their results. */
template <std::size_t SIZE = 10>
class Pool : private ::Pool<false, SIZE> {
public:
   /** @brief Duration type used to schedule delayed dispatch calls. */
   using duration = typename ::Pool<false, SIZE>::duration;
   /** @brief Time-point type used for absolute scheduling in Dispatch calls. */
   using time_point = typename ::Pool<false, SIZE>::time_point;

   /** @brief Construct a pool with a name prefix used for worker threads.
    *
    * @param thread_name Name prefix used when naming the worker threads.
    * @throws std::bad_alloc When allocating the pool's name or queue fails.
    * @throws std::system_error When a worker thread cannot be started.
    */
   explicit Pool(std::string_view thread_name) noexcept(false)
      : ::Pool<false, SIZE>{thread_name} {}

   using ::Pool<false, SIZE>::Stop;
   using ::Pool<false, SIZE>::ThreadIds;

   /** @brief Dispatch a function to be executed on the pool's thread, returning a promise for its
    * result.
    *
    * @tparam FUN Type of the function to be executed.
    * @param func Function to be executed.
    * @param until Optional time point until which the function should be executed. If not provided,
    * executes as soon as possible.
    * @return Promise that resolves with the function's return value or rejects if the queue is
    * stopped.
    * @throws std::bad_alloc When allocating the callable wrapper or the returned promise fails.
    * @throws std::exception When moving the callable fails.
    */
   template <class FUN>
      requires(promise::weak_function_constructible<FUN>)
   [[nodiscard]] auto Dispatch(
     FUN&& func,
     typename std::optional<std::variant<typename Pool::time_point, typename Pool::duration>>
       until = std::nullopt
   ) const noexcept(false) {
      auto dispatch = [this, func = std::forward<FUN>(func)](
                        std::optional<typename Pool::time_point> until
                      ) constexpr mutable {
         if constexpr (promise::IS_FUNCTION<FUN> && !IS_MOVE_ONLY_FUNCTION<FUN>) {
            return DispatchImpl(
              std::move_only_function<promise::signature_t<FUN>>{
                [func = std::move(func)](auto&&... args) mutable {
                   return func(std::forward<decltype(args)>(args)...);
                }
              },
              until
            );
         } else if constexpr (IS_MOVE_ONLY_FUNCTION<FUN>) {
            return DispatchImpl(std::move(func), until);
         } else {
            return DispatchImpl(
              std::move_only_function<promise::signature_t<FUN>>{std::move(func)}, until
            );
         }
      };

      if (until) {
         if (std::holds_alternative<typename Pool::time_point>(*until)) {
            return dispatch(std::get<typename Pool::time_point>(*until));
         } else {
            return dispatch(steady_clock::now() + std::get<typename Pool::duration>(*until));
         }
      } else {
         return dispatch(std::nullopt);
      }
   }

   /**
    * @brief Dispatch a function to be executed on the pool's thread, returning a promise for its
    * result.
    *
    * @tparam RETURN Return type of the function.
    * @param until Optional time point until which the function should be executed. If not
    * provided, executes as soon as possible.
    * @return Promise that resolves with the function's return value or rejects if the queue is
    * stopped.
    * @throws std::bad_alloc When allocating the promise state or queued task fails.
    * @throws std::exception When moving the task into the queue fails.
    */
   [[nodiscard]] Promise<void> Dispatch(
     std::optional<typename Pool::time_point> until = std::nullopt
   ) const noexcept(false) {
      auto [promise, resolve, reject] = Promise<void>::Create();
      // Watch the state across the wait without owning a second promise handle: the returned
      // handle is the only counted handle, so dropping it is what wakes the worker below.
      auto watcher = promise.Watch();
      if (
        auto [dispatched, func] = ::Pool<false, SIZE>::Dispatch(
          [resolve = std::move(resolve), watcher = std::move(watcher)]() mutable {
             // Wait until the promise is actually awaited (or its last handle dropped) before
             // resolving, to ensure the caller is called from within this thread.
             watcher.WaitAwaited(0);
             (*resolve)();
          },
          until
        );
        !dispatched
      ) {
         // Keep func alive until here to ensure the promise is rejected if the queue is stopped
         // before deletion.
         (void)func;
         reject->template Apply<QueueStopped>(this->GetName());
      }

      return std::move(promise);
   };
   /** @brief Dispatch a function to be executed on the pool's thread after a certain delay,
    * returning a promise for its result.
    *
    * @tparam RETURN Return type of the function.
    * @param delay Delay after which the function should be executed.
    * @return Promise that resolves with the function's return value or rejects if the queue is
    * stopped.
    * @throws std::bad_alloc When allocating the promise state or queued task fails.
    * @throws std::exception When moving the task into the queue fails.
    */
   [[nodiscard]] Promise<void> Dispatch(typename Pool::duration delay) const noexcept(false) {
      return Dispatch(steady_clock::now() + delay);
   };

private:
   /** @brief Dispatch a function to be executed on the pool's thread, returning a promise for its
    * result.
    *
    * @tparam RETURN Return type of the function.
    * @param func Function to be executed.
    * @param until Optional time point until which the function should be executed. If not provided,
    * executes as soon as possible.
    * @return Promise that resolves with the function's return value or rejects if the queue is
    * stopped.
    * @throws std::bad_alloc When allocating the promise state or queued task fails.
    * @throws std::exception When moving the task into the queue fails.
    */
   template <class RETURN>
   [[nodiscard]] Promise<RETURN> DispatchImpl(
     std::move_only_function<RETURN()>&&      func,
     std::optional<typename Pool::time_point> until = std::nullopt
   ) const noexcept(false) {
      auto [promise, resolve, reject] = Promise<RETURN>::Create();
      if (
        auto [dispatched, func2] = ::Pool<false, SIZE>::Dispatch(
          [resolve = std::move(resolve), reject, func = std::move(func)]() mutable {
             try {
                if constexpr (std::is_void_v<RETURN>) {
                   func();
                   (*resolve)();
                } else {
                   (*resolve)(func());
                }
             } catch (...) {
                (*reject)(std::current_exception());
             }
          },
          until
        );
        !dispatched
      ) {
         // Keep func alive until here to ensure the promise is rejected if the queue is stopped
         // before deletion.
         (void)func2;
         reject->template Apply<QueueStopped>(this->GetName());
      }

      return std::move(promise);
   }

   /** @brief Dispatch a function to be executed on the pool's thread, returning a promise for its
    * result.
    *
    * @tparam RETURN Return type of the function.
    * @param func Function to be executed.
    * @param until Optional time point until which the function should be executed. If not provided,
    * executes as soon as possible.
    * @return Promise that resolves with the function's return value or rejects if the queue is
    * stopped.
    * @throws std::bad_alloc When allocating the promise state or queued task fails.
    * @throws std::exception When moving the task into the queue fails.
    */
   template <class RETURN>
   [[nodiscard]] auto DispatchImpl(
     std::move_only_function<void(Resolve<RETURN> const&, Reject const&)>&& func,
     std::optional<typename Pool::time_point>                               until = std::nullopt
   ) const noexcept(false) {
      auto [promise, resolve, reject] = Promise<RETURN>::Create();
      if (
        auto [dispatched, func2] = ::Pool<false, SIZE>::Dispatch(
          [resolve = std::move(resolve), reject, func = std::move(func)] mutable {
             try {
                func(*resolve, *reject);
             } catch (...) {
                (*reject)(std::current_exception());
             }
          },
          until
        );
        !dispatched
      ) {
         // Keep func alive until here to ensure the promise is rejected if the queue is stopped
         // before deletion.
         (void)func2;
         reject->template Apply<QueueStopped>(this->GetName());
      }

      return std::move(promise);
   }
};

}  // namespace promise
