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

#include "details/Resolve.inl"
#include "details/Promise.inl"
#include "details/Resolver.inl"

namespace promise {

/** @brief Creates a void resolver callback wrapper.
 *
 * @param resolver Shared resolver state used to resolve the promise.
 */
Resolve<void>::Resolve(std::shared_ptr<Resolver<void>> resolver) noexcept
   : resolver_(std::move(resolver))
   , raw_resolver_(resolver_.get()) {}

/**
 * @brief Construct a void resolver owned by a resolver (non-owning back-reference).
 *
 * @param resolver Resolver shared state.
 */
Resolve<void>::Resolve(Resolver<void>* resolver) noexcept
   : raw_resolver_(resolver) {}

/**
 * @brief Get the non-owning resolver back-reference.
 *
 * @return Pointer to the resolver state this handle forwards to.
 */
Resolver<void>*
Resolve<void>::GetResolver() const noexcept {
   return raw_resolver_;
}

/** @brief Resolves the underlying void promise.
 *
 * @return true when resolution succeeds.
 * @throws std::exception Any exception propagated by the resolved continuation or resumed coroutine
 * (or std::bad_alloc while allocating internal state).
 */
bool
Resolve<void>::operator()() const noexcept(false) {
   return raw_resolver_->Resolve();
}

/** @brief Indicates whether the underlying resolver is done.
 *
 * @return true when the resolver reached a terminal state.
 */
Resolve<void>::
operator bool() const noexcept {
   return raw_resolver_->Done();
}

std::shared_ptr<Resolve<void>>
Resolve<void>::Create(std::shared_ptr<Resolver<void>> resolver) noexcept(false) {
   /** @brief Helper enabling std::make_shared on the protected Resolve constructor. */
   struct MakeSharedEnabler : public Resolve<void> {
      MakeSharedEnabler(std::shared_ptr<Resolver<void>> resolver) noexcept
         : Resolve<void>(std::move(resolver)) {}
   };
   return std::make_shared<MakeSharedEnabler>(std::move(resolver));
}

}  // namespace promise
