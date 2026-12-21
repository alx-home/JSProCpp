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

#include "../core/Handle.h"

#include <cassert>
#include <utils/Scoped.h>

namespace promise {

/**
 * @brief Get the return object for this promise.
 *
 * @return Promise details reference.
 * @throws std::bad_alloc When allocating the promise state or handle fails.
 */
template <class T, bool WITH_RESOLVER>
details::WPromise<T>
Handle<T, WITH_RESOLVER>::PromiseType::get_return_object() noexcept(false) {
   details::IPromise<T, WITH_RESOLVER> object{handle_type::from_promise(*this)};
   return details::WPromise<T>{static_cast<details::WPromise<T>&&>(object)};
}

/**
 * @brief Get the parent promise details.
 *
 * @return Parent promise details pointer.
 */
template <class T, bool WITH_RESOLVER>
typename Handle<T, WITH_RESOLVER>::PromiseType::Parent*
Handle<T, WITH_RESOLVER>::PromiseType::GetParent() const noexcept {  // GCOVR_EXCL_LINE
   return parent_;                                                   // GCOVR_EXCL_LINE
}

template <class T, bool WITH_RESOLVER>
[[nodiscard]] constexpr bool
Handle<T, WITH_RESOLVER>::PromiseType::InitSuspend::await_ready() const noexcept {
   return false;
}

/**
 * @brief Suspend the coroutine at initial suspension.
 *
 * @param h Coroutine handle.
 */
template <class T, bool WITH_RESOLVER>
constexpr void
Handle<T, WITH_RESOLVER>::PromiseType::InitSuspend::await_suspend(
  std::coroutine_handle<> h
) const noexcept {
   (void)h;
}

/**
 * @brief Complete initial suspend and attach a resolver.
 * @note Best practice: create resolver promises via MakePromise/MakeRPromise.
 *
 * @throws Nothing. The specifier is part of the coroutine protocol; the only failure mode is a
 *         debug assertion when the promise was not created through
 *         MakePromise/MakeRPromise/WPromise.
 */
template <class T, bool WITH_RESOLVER>
constexpr void
Handle<T, WITH_RESOLVER>::PromiseType::InitSuspend::await_resume() const noexcept(false) {
   assert(
     self_.resolver_
     && "Promise with resolver must be created with promise helpers (MakePromise / MakeRPromise / "
        "WPromise)"
   );
}

/**
 * @brief Initial suspend hook.
 *
 * @return Awaitable initial suspend object.
 */
template <class T, bool WITH_RESOLVER>
typename Handle<T, WITH_RESOLVER>::PromiseType::InitSuspend
Handle<T, WITH_RESOLVER>::PromiseType::initial_suspend() noexcept {
   assert(this->parent_);
   return {.self_ = *this->parent_};
}

/**
 * @brief Final suspend hook.
 *
 * @return Final suspend awaitable.
 */
template <class T, bool WITH_RESOLVER>
typename Handle<T, WITH_RESOLVER>::PromiseType::FinalSuspend
Handle<T, WITH_RESOLVER>::PromiseType::final_suspend() noexcept {
   // Resolving below may drop the last external reference to `parent_` (the awaiter's WPromise is
   // destroyed as soon as it resumes, and the resolver's own reference is released when Resolve
   // returns), while the ScopeExit still writes to it after the resolution. Holding a strong
   // reference for the duration of final_suspend keeps `parent_` alive until the ScopeExit ran.
   assert(parent_);
   auto const keep_alive = parent_->weak_from_this().lock();

   ScopeExit _{[this] constexpr {
      std::unique_lock lock{parent_->mutex_};
      assert(parent_);
      parent_->handle_   = nullptr;
      parent_->function_ = nullptr;
      parent_->cv_.notify_all();

      if (parent_->IsDone(lock)) {
         parent_->OnResolved(lock);
      }
   }};

   if (delayed_return_) {
      auto delayed_return = std::move(*delayed_return_);
      delayed_return_     = std::nullopt;

      if constexpr (IS_VOID) {
         parent_->resolver_->Reject(std::move(delayed_return));
      } else {
         if (delayed_return.exception_) {
            parent_->resolver_->Reject(std::move(delayed_return.exception_));
         } else {
            assert(!WITH_RESOLVER && "Resolver promises must not return values");
            parent_->resolver_->Resolve(std::move(*delayed_return.value_));
         }
      }
   } else if constexpr (IS_VOID && !WITH_RESOLVER) {
      parent_->resolver_->Resolve();
   } else {
      assert(IS_VOID && "Non-void promises must return a value or throw");
   }

   return {};
}

/**
 * @brief Handle an unhandled exception in the coroutine.
 */
template <class T, bool WITH_RESOLVER>
void
Handle<T, WITH_RESOLVER>::PromiseType::unhandled_exception() noexcept {
   assert(!delayed_return_);

   if constexpr (IS_VOID) {
      delayed_return_.emplace(std::current_exception());
   } else {
      // Store the exception by field: a ValueReturn(std::exception_ptr) constructor would win
      // overload resolution over the value constructor when T is itself std::exception_ptr.
      delayed_return_.emplace();
      delayed_return_->exception_ = std::current_exception();
   }
}

template <class T, bool WITH_RESOLVER>
template <class FUN>
   requires(IS_PROMISE_FUNCTION<FUN>)
details::WPromise<return_t<return_t<FUN>>>
Handle<T, WITH_RESOLVER>::PromiseType::await_transform(FUN&& fun) noexcept(false) {
   // If the awaitable is a promise function, we create a new promise for it and
   // return it as an awaitable.
   return std::forward<FUN>(fun);
}

template <class T, bool WITH_RESOLVER>
template <class FUN>
   requires(!IS_PROMISE_FUNCTION<FUN>)
FUN&&
Handle<T, WITH_RESOLVER>::PromiseType::await_transform(FUN&& fun) noexcept {
   // If the await_transform is not a promise function, we just forward it as a
   // normal awaitable.
   return std::forward<FUN>(fun);
}

/**
 * @brief Construct a promise handle from a coroutine handle.
 *
 * @param handle Coroutine handle to manage.
 */
template <class T, bool WITH_RESOLVER>
Handle<T, WITH_RESOLVER>::Handle(handle_type handle) noexcept
   : handle_{std::move(handle)} {
   // `parent_` is recorded by AttachParent(), called from the derived constructor: downcasting to
   // the most-derived type while this base subobject is still being constructed is undefined
   // behaviour (reported by -fsanitize=vptr).
}

/**
 * @brief Records this handle as the owner of its coroutine state.
 */
template <class T, bool WITH_RESOLVER>
void
Handle<T, WITH_RESOLVER>::AttachParent() noexcept {
   if (handle_) {
      handle_.promise().parent_ = static_cast<details::Promise<T, WITH_RESOLVER>*>(this);
   }
}

/**
 * @brief Check if resolved using an existing lock.
 *
 * @param lock Active lock for thread-safe access.
 *
 * @return True if resolved.
 */
template <class T, bool WITH_RESOLVER>
template <class SELF>
[[nodiscard]] bool
Handle<T, WITH_RESOLVER>::IsResolved(this SELF&& self, Lock lock) noexcept {
   return self.ValuePromise::IsResolved(lock);
}

/**
 * @brief Check if done using an existing lock.
 *
 * @param lock Active lock for thread-safe access.
 *
 * @return True if resolved or rejected.
 */
template <class T, bool WITH_RESOLVER>
template <class SELF>
[[nodiscard]] bool
Handle<T, WITH_RESOLVER>::IsDone(this SELF&& self, Lock lock) noexcept {
   assert(self.resolver_);
   return self.ValuePromise::IsResolved(lock) || (self.resolver_->exception_ != nullptr);
}

/**
 * @brief Wait for the promise to be resolved or rejected.
 * @throws std::system_error When locking the promise mutex fails.
 */
template <class T, bool WITH_RESOLVER>
void
Handle<T, WITH_RESOLVER>::WaitDone() noexcept(false) {
   std::shared_lock lock{mutex_};
   cv_.wait(lock, [this, &lock]() constexpr {
      return this->IsDone(lock) && this->Done(lock);
   });
}

/**
 * @brief Wait for the promise to be awaited.
 *
 * @param current_count Optional current use count to wait from a specific
 * point.
 * @throws std::system_error When locking or waiting on the promise condition variable fails.
 */
template <class T, bool WITH_RESOLVER>
template <class SELF>
void
Handle<T, WITH_RESOLVER>::WaitAwaited(
  this SELF const&           self,
  std::optional<std::size_t> current_count
) noexcept(false) {
   std::shared_lock lock{self.mutex_};

   auto const last_count = current_count ? *current_count : self.use_count_.load();

   self.cv_.wait(lock, [&self, last_count]() constexpr {
      return (self.use_count_ > last_count) || self.abandoned_ || self.detached_;
   });
}

/**
 * @brief Check if rejected using an existing lock.
 *
 * @param lock Active lock for thread-safe access.
 *
 * @return True if rejected.
 */
template <class T, bool WITH_RESOLVER>
template <class SELF>
[[nodiscard]] bool
Handle<T, WITH_RESOLVER>::IsRejected(this SELF&& self, Lock) noexcept {
   assert(self.resolver_);
   return (self.resolver_->exception_ != nullptr);
}

/**
 * @brief Check if rejected using an existing lock.
 *
 * @param lock Active lock for thread-safe access.
 *
 * @return True if rejected.
 * @throws std::system_error When locking the promise mutex fails.
 */
template <class T, bool WITH_RESOLVER>
template <class SELF>
[[nodiscard]] bool
Handle<T, WITH_RESOLVER>::IsRejected(this SELF&& self) noexcept(false) {
   std::shared_lock lock{self.mutex_};
   return self.IsRejected(lock);
}

/**
 * @brief Check if done.
 *
 * @return True if resolved or rejected.
 * @throws std::system_error When locking the promise mutex fails.
 */
template <class T, bool WITH_RESOLVER>
template <class SELF>
[[nodiscard]] bool
Handle<T, WITH_RESOLVER>::IsDone(this SELF&& self) noexcept(false) {
   std::shared_lock lock{self.mutex_};
   return self.IsDone(lock);
}

/**
 * @brief Resume awaiters once resolved.
 *
 * @param lock Active lock for thread-safe access.
 * @throws std::exception Any exception propagated by a resumed coroutine or registered awaiter
 * callback.
 */
template <class T, bool WITH_RESOLVER>
template <class SELF>
void
Handle<T, WITH_RESOLVER>::OnResolved(
  this SELF&&                          self,
  std::unique_lock<std::shared_mutex>& lock
) noexcept(false) {
   // If not Done, will be done on final_suspends
   if (self.Done(lock)) {
      self.cv_.notify_all();
      std::vector<typename std::remove_cvref_t<SELF>::Awaiter> awaiters{};

      self.awaiters_.swap(awaiters);
      assert(self.awaiters_.empty());

      auto const save_self = std::move(self.self_owned_);
      lock.unlock();

      // We must not use self anymore !
      for (auto const& awaiter : awaiters) {
         if (std::holds_alternative<std::coroutine_handle<>>(awaiter)) {
            assert(std::get<std::coroutine_handle<>>(awaiter));
            std::get<std::coroutine_handle<>>(awaiter).resume();
         } else {
            using AwaitFunction = typename details::Promise<T, WITH_RESOLVER>::AwaitFunction;
            assert(std::holds_alternative<AwaitFunction>(awaiter));
            std::get<AwaitFunction>(awaiter).func_();
         }
      }
   }
}

/**
 * @brief Detach the promise details from this handle.
 *
 * The detached handle is relinquished: it is removed from the owning handle count. A pending
 * promise without an abandon handler is marked detached under the same lock and keeps itself
 * alive through self_owned_ until it completes: it is never abandoned afterwards.
 *
 * A cancellation-aware pending promise (one that registered an OnAbandon handler, such as
 * Mutex::Lock() / LockGuard::Lock()) cannot simply be exempted from abandonment when it is the
 * last handle and no awaiter consumes it: nobody remains to release the acquired resource. It
 * is then cancelled explicitly (handler invoked with `abandoned == false`) and Detach() waits
 * for its completion, like dropping the last handle. When another live handle still owns the
 * promise (or an awaiter is registered), detaching a copy only relinquishes that copy: the
 * promise is neither cancelled nor marked detached, and the remaining handle keeps ownership.
 *
 * @param self Shared ownership of the promise details.
 *
 * @return Reference to promise details.
 * @throws std::system_error When locking or waiting on the promise state fails. Exceptions thrown
 * by an abandon/cancellation handler are swallowed internally.
 */
template <class T, bool WITH_RESOLVER>
details::Promise<T, WITH_RESOLVER>&
Handle<T, WITH_RESOLVER>::Detach(
  std::shared_ptr<details::Promise<T, WITH_RESOLVER>>&& self
) && noexcept(false) {
   assert(self);

   bool cancel_aware = false;
   {
      std::unique_lock lock{self->mutex_};

      auto& result = *self;
      // This handle stops being an owning handle. The lock is held across the decrement and the
      // detached_ flag update so a concurrent last-handle drop that observes a zero count in
      // ReleaseDetails either sees detached_ == true or is ordered after this handle's decrement.
      auto const remaining = result.RemoveHandle();

      if (!IsDone(lock)) {
         if (result.abandon_handler_ && result.awaiters_.empty()) {
            if (remaining == 0) {
               // Cancellation-aware and no handle/consumer remains: cancel rather than detach.
               cancel_aware = true;
            } else {
               // Other live handles still own the promise: only relinquish this copy. Do not set
               // detached_: a later drop of the remaining handle must still cancel it (or report)
               // as usual instead of hitting the IsDetached() early-return in ReleaseDetails.
               return result;
            }
         } else {
            // Either a plain fire-and-forget promise, or a source handle consumed by an rvalue
            // continuation (awaiters remain): keep the state alive for its consumers.
            result.self_owned_ = std::move(self);
            result.detached_   = true;
            result.cv_.notify_all();
         }
      }

      if (!cancel_aware) {
         return result;
      }
   }

   // Cancellation-aware promise: no handle or consumer remains to release what the operation will
   // acquire, so cancel it explicitly instead of detaching fire-and-forget.
   self->RequestCancel();
   try {
      self->WaitDone();
   } catch (...) {  // GCOVR_EXCL_LINE
   }

   return *self;
}

/**
 * @brief Whether this promise was detached as fire-and-forget.
 */
template <class T, bool WITH_RESOLVER>
[[nodiscard]] bool
Handle<T, WITH_RESOLVER>::IsDetached() noexcept {
   std::shared_lock lock{mutex_};
   return detached_;
}

template <class T, bool WITH_RESOLVER>
void
Handle<T, WITH_RESOLVER>::VDetach() && noexcept {  // GCOVR_EXCL_LINE
   assert(false);                                  // GCOVR_EXCL_LINE
}

template <class T, bool WITH_RESOLVER>
Handle<T, WITH_RESOLVER>::~Handle() noexcept {
   assert(!this->handle_);
}

/**
 * @brief Check if the coroutine handle is cleared.
 *
 * @param lock Active lock for thread-safe access.
 *
 * @return True if the coroutine is complete.
 */
template <class T, bool WITH_RESOLVER>
[[nodiscard]] bool
Handle<T, WITH_RESOLVER>::Done(Lock lock) const noexcept {
   (void)lock;
   return handle_ == nullptr;
}

}  // namespace promise
