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

/**
 * Template definitions are included by default so a single `#include <promise/promise.h>` is
 * enough.
 *
 * Define `JSPROCPP_NO_INSTANTIATION` (or the historical `PROMINSE_NO_INSTANTIATION_` spelling)
 * before this header to include declarations only. This is the supported way to build your own
 * translation unit that includes the `.inl` files it needs and explicitly instantiates the promise
 * types it uses, keeping the umbrella header from pulling in every instantiation.
 *
 * @code
 * #define JSPROCPP_NO_INSTANTIATION
 * #include <promise/promise.h>
 * #include <promise/details/Promise.inl>
 * #include <promise/details/WPromise.inl>
 *
 * template class promise::details::IPromise<int, false>;
 * @endcode
 */
#if !defined(JSPROCPP_NO_INSTANTIATION) && !defined(PROMINSE_NO_INSTANTIATION_)

#   include "details/helpers.inl"
#   include "details/Resolver.inl"
#   include "details/Resolve.inl"
#   include "details/Reject.inl"
#   include "details/WPromise.inl"
#   include "details/Handle.inl"
#   include "details/Promise.inl"

#endif  // JSPROCPP_NO_INSTANTIATION
