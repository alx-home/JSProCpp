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

#include "../promise.h"

#include <utils/MessageQueueProxy.inl>

namespace utils::queue {
/**
 * @brief Dispatch a callback to be executed on the queue and return a promise for its result.
 *
 * @tparam T Return type of the callback.
 * @param callback Callable invoked with the object; its return value resolves the promise.
 * @return Promise that resolves with the callback's return value, or rejects if the queue is
 * stopped.
 * @throws std::bad_alloc When allocating the promise state or queued task fails.
 * @throws std::exception When moving the callback or task into the queue fails.
 */
template <class OBJECT, class OBJECT_PUBLIC>
template <class T>
   requires(!std::is_void_v<T>)
Promise<T>
Proxy<OBJECT, OBJECT_PUBLIC>::operator()(std::function<T(OBJECT_PUBLIC&)>&& callback) noexcept(
  false
) {
   return details_.MessageQueue::Ensure([this, callback = std::move(callback)]() mutable -> T {
      return callback(details_);
   });
}
}  // namespace utils::queue
