#include "../TestCommon.h"

namespace {

Promise<int>
GenericCoroutine() {
   co_return 42;
}

Promise<int>
GenericResolverCoroutine(Resolve<int> const& resolve, Reject const&, int value) {
   resolve(value + 1);
   co_return;
}

Promise<int>
GenericWrapper() {
   return GenericCoroutine();
}

Promise<int>
GenericResolvedWrapper() {
   return Promise<int>::Resolve(7);
}

struct GenericHost {
   Promise<int> ResolverMethod(Resolve<int> const& resolve, Reject const&, int value) {
      resolve(value * 2);
      co_return;
   }

   Promise<int> PlainMethod(int value) { co_return value + 5; }
};

// Only the first explicit parameter selects resolver mode. Member functions and lambdas get
// their implicit object parameter prepended by the compiler before the explicit parameters.
using PlainPromiseType    = promise::Handle<int, false>::CoroutinePromiseType;
using ResolverPromiseType = promise::Handle<int, true>::CoroutinePromiseType;

static_assert(std::is_same_v<
              std::coroutine_traits<Promise<int>, Resolve<int> const&>::promise_type,
              ResolverPromiseType>);
static_assert(std::is_same_v<
              std::coroutine_traits<Promise<int>, Reject const&>::promise_type,
              ResolverPromiseType>);
static_assert(
  std::is_same_v<std::coroutine_traits<Promise<int>, int>::promise_type, PlainPromiseType>
);
static_assert(std::is_same_v<
              std::coroutine_traits<Promise<int>, int, Resolve<int> const&>::promise_type,
              PlainPromiseType>);
static_assert(std::is_same_v<
              std::coroutine_traits<Promise<int>, GenericHost&, Resolve<int> const&>::promise_type,
              ResolverPromiseType>);
static_assert(std::is_same_v<
              std::coroutine_traits<Promise<int>, GenericHost const&, Reject const&>::promise_type,
              ResolverPromiseType>);
static_assert(std::is_same_v<
              std::coroutine_traits<Promise<int>, GenericHost&, int>::promise_type,
              PlainPromiseType>);

}  // namespace

TEST_CASE(
  "Generic Promise covers coroutine functions and wrapper functions",
  "[Promise][Generic]"
) {
   static_assert(std::is_same_v<Promise<int>, promise::details::WPromise<int>>);

   RunWithTimeout(5s, [] {
      auto plain = MakePromise(GenericCoroutine);
      plain.WaitDone();
      REQUIRE(plain.Resolved());
      REQUIRE(plain.Value() == 42);

      auto resolved = MakePromise(GenericResolverCoroutine, 41);
      resolved.WaitDone();
      REQUIRE(resolved.Resolved());
      REQUIRE(resolved.Value() == 42);

      auto wrapped = MakePromise(GenericWrapper);
      wrapped.WaitDone();
      REQUIRE(wrapped.Resolved());
      REQUIRE(wrapped.Value() == 42);

      auto already_resolved = MakePromise(GenericResolvedWrapper);
      already_resolved.WaitDone();
      REQUIRE(already_resolved.Resolved());
      REQUIRE(already_resolved.Value() == 7);

      std::vector<Promise<int>> stored;
      stored.emplace_back(std::move(plain));
      stored.emplace_back(std::move(resolved));
      stored.emplace_back(std::move(wrapped));
      stored.emplace_back(std::move(already_resolved));
      for (auto const& promise : stored) {
         REQUIRE(promise.Done());
         REQUIRE(promise.Resolved());
      }
   });
}

TEST_CASE(
  "Directly called coroutine starts lazily on state queries and chaining",
  "[Promise][Generic]"
) {
   RunWithTimeout(5s, [] {
      auto queried = GenericCoroutine();
      REQUIRE(queried.Resolved());
      REQUIRE(queried.Done());
      REQUIRE_FALSE(queried.Rejected());
      REQUIRE(queried.Value() == 42);
      REQUIRE(queried.Exception() == nullptr);
      REQUIRE(queried.Awaiters() == 0);
      REQUIRE(queried.UseCount() == 0);
      queried.WaitDone();

      auto source  = GenericCoroutine();
      auto chained = source.Then([](int value) {
         return value + 1;
      });
      chained.WaitDone();
      REQUIRE(chained.Resolved());
      REQUIRE(chained.Value() == 43);

      auto watched = GenericCoroutine();
      auto watcher = watched.Watch();
      REQUIRE(watcher.Valid());
      REQUIRE(watcher.Done());
      watched.WaitDone();
      REQUIRE(watched.Resolved());

      // Dropping an unstarted direct coroutine starts it through the destructor path.
      {
         auto dropped = GenericCoroutine();
      }

      // A plain wrapper function returning a direct coroutine call behaves like a normal handle.
      auto wrapped = GenericWrapper();
      REQUIRE(wrapped.Resolved());
      REQUIRE(wrapped.Done());
      REQUIRE(wrapped.Value() == 42);

      auto outer = Promise<int>{[]() -> Promise<int> {
         auto inner = GenericCoroutine();
         co_return co_await inner + 1;
      }};
      outer.WaitDone();
      REQUIRE(outer.Resolved());
      REQUIRE(outer.Value() == 43);
   });
}

TEST_CASE(
  "Generic Promise deduces resolver mode for member coroutine functions",
  "[Promise][Generic]"
) {
   RunWithTimeout(5s, [] {
      GenericHost host;

      auto resolver_member = MakePromise(
        [&host](Resolve<int> const& resolve, Reject const& reject, int value) {
           return host.ResolverMethod(resolve, reject, value);
        },
        21
      );
      resolver_member.WaitDone();
      REQUIRE(resolver_member.Resolved());
      REQUIRE(resolver_member.Value() == 42);

      auto plain_member = MakePromise([&host]() -> Promise<int> {
         return host.PlainMethod(3);
      });
      plain_member.WaitDone();
      REQUIRE(plain_member.Resolved());
      REQUIRE(plain_member.Value() == 8);
   });
}
