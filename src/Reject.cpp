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

#include "details/Reject.inl"

#include <functional>

namespace promise {

/**
 * @brief Create a shared Reject handle from a move-only reject callback.
 *
 * Uses a local make_shared enabler so construction stays compatible with
 * std::make_shared while keeping Reject construction encapsulated.
 *
 * @param impl Move-only callback invoked when rejection is applied.
 *
 * @return Shared Reject instance owning the callback.
 * @throws std::bad_alloc When allocating the shared Reject handle fails.
 */
std::shared_ptr<Reject>
Reject::Create(std::move_only_function<bool(std::exception_ptr)> impl) noexcept(false) {
   /** @brief Helper enabling std::make_shared on the protected Reject constructor. */
   struct MakeSharedEnabler : public Reject {
      MakeSharedEnabler(std::move_only_function<bool(std::exception_ptr)> impl) noexcept
         : Reject(std::move(impl)) {}
   };
   return std::make_shared<MakeSharedEnabler>(std::move(impl));
}

}  // namespace promise
