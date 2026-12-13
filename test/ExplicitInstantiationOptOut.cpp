// Verifies the documented opt-out: with JSPROCPP_NO_INSTANTIATION defined, <promise/promise.h>
// provides declarations only, and a consumer includes the definitions it needs and explicitly
// instantiates the promise types it uses.
#define JSPROCPP_NO_INSTANTIATION

#include <promise/promise.h>

#include <promise/details/helpers.inl>
#include <promise/details/Resolver.inl>
#include <promise/details/Resolve.inl>
#include <promise/details/Reject.inl>
#include <promise/details/WPromise.inl>
#include <promise/details/Handle.inl>
#include <promise/details/Promise.inl>

namespace promise::details {
// Types not instantiated by ExplicitInstantiation.cpp, so the symbols are unique to this TU.
template class IPromise<long, false>;
template class IPromise<long, true>;
template class WPromise<long>;
}  // namespace promise::details
