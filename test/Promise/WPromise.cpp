#include "../TestCommon.h"

using Matrix = test_types::Matrix;

TEMPLATE_LIST_TEST_CASE(
  "Promise static helpers and detach APIs",
  "[Promise][Promise]",
  Matrix::PromiseValueTypes
) {
   using T = TestType;
   RunWithTimeout(2s, [&] {
      auto resolved = Promise<T>::Resolve(test_types::ValueFromInt<T>(9));
      REQUIRE(resolved.Resolved());
      REQUIRE(resolved.Value() == test_types::ValueFromInt<T>(9));

      auto rejected = Promise<T>::template Reject<TestError>("wreject");
      REQUIRE(rejected.Rejected());
      RequireException<TestError>(rejected.Exception());

      auto [pending, resolve, reject] = Promise<T>::Create();
      REQUIRE_FALSE(pending.Done());
      REQUIRE((*resolve)(test_types::ValueFromInt<T>(12)));
      REQUIRE_FALSE((*reject)(std::make_exception_ptr(TestError{"ignored"})));
      REQUIRE(pending.Resolved());
      REQUIRE(pending.Value() == test_types::ValueFromInt<T>(12));

      auto detached = Promise{[]() -> Promise<void> {
         co_return;
      }};
      std::move(detached).Detach();

      auto vdetached = Promise{[]() -> Promise<void> {
         co_return;
      }};
      std::move(vdetached).VDetach();
   });
}

TEMPLATE_LIST_TEST_CASE(
  "Promise VAwait and co_await adapters",
  "[Promise][Promise]",
  Matrix::PromiseValueTypes
) {
   using T = TestType;
   RunWithTimeout(2s, [&] {
      auto as_vpromise = Promise<T>::Resolve(test_types::ValueFromInt<T>(17));
      auto pointer     = std::move(as_vpromise).template ToPointer<promise::VPromise>();

      auto& erased_awaitable = pointer->VAwait();
      REQUIRE(erased_awaitable.await_ready());
      REQUIRE_FALSE(erased_awaitable.await_suspend(std::noop_coroutine()));
      REQUIRE_NOTHROW(erased_awaitable.await_resume());

      auto typed = Promise<T>::Resolve(test_types::ValueFromInt<T>(23));
      auto aw1   = typed.operator co_await();
      REQUIRE(aw1.await_ready());
      REQUIRE(aw1.await_resume() == test_types::ValueFromInt<T>(23));

      auto        const_resume_source = typed.operator co_await();
      auto const& const_aw            = const_resume_source;
      REQUIRE(const_aw.await_ready());
      REQUIRE(const_aw.await_resume() == test_types::ValueFromInt<T>(23));

      auto aw2 = operator co_await(typed);
      REQUIRE(aw2.await_ready());
      REQUIRE(aw2.await_resume() == test_types::ValueFromInt<T>(23));
   });
}

TEMPLATE_LIST_TEST_CASE(
  "Promise rvalue Then Catch Finally paths",
  "[Promise][Promise]",
  Matrix::PromiseValueTypes
) {
   using T = TestType;
   RunWithTimeout(2s, [&] {
      auto value_source = Promise<T>::Resolve(test_types::ValueFromInt<T>(4));
      auto then_chain   = std::move(value_source).Then([](T const& value) {
         return test_types::BumpValue<T>(value, 6);
      });
      REQUIRE(then_chain.Resolved());
      REQUIRE(then_chain.Value() == test_types::BumpValue<T>(test_types::ValueFromInt<T>(4), 6));

      auto reject_source = Promise<T>::template Reject<TestError>("rvalue catch");
      auto catch_chain   = std::move(reject_source).Catch([](TestError const&) {
         return test_types::ValueFromInt<T>(99);
      });
      REQUIRE(catch_chain.Resolved());
      REQUIRE(catch_chain.Value() == test_types::ValueFromInt<T>(99));

      bool finally_called = false;
      auto finally_source = Promise<T>::Resolve(test_types::ValueFromInt<T>(12));
      auto finally_chain  = std::move(finally_source).Finally([&finally_called] {
         finally_called = true;
      });
      REQUIRE(finally_chain.Resolved());
      REQUIRE(finally_chain.Value() == test_types::ValueFromInt<T>(12));
      REQUIRE(finally_called);
   });
}

TEST_CASE("Promise void adapters and rvalue chaining", "[Promise][Promise]") {
   RunWithTimeout(2s, [&] {
      auto typed_void = Promise<void>::Resolve();
      auto aw1        = typed_void.operator co_await();
      REQUIRE(aw1.await_ready());
      REQUIRE_NOTHROW(aw1.await_resume());

      auto        const_void_source = typed_void.operator co_await();
      auto const& const_void_aw     = const_void_source;
      REQUIRE(const_void_aw.await_ready());
      REQUIRE_NOTHROW(const_void_aw.await_resume());

      auto aw2 = operator co_await(typed_void);
      REQUIRE(aw2.await_ready());
      REQUIRE_NOTHROW(aw2.await_resume());

      auto  as_vpromise = Promise<void>::Resolve();
      auto  pointer     = std::move(as_vpromise).ToPointer<promise::VPromise>();
      auto& erased      = pointer->VAwait();
      REQUIRE(erased.await_ready());
      REQUIRE_FALSE(erased.await_suspend(std::noop_coroutine()));
      REQUIRE_NOTHROW(erased.await_resume());

      auto then_chain = Promise<void>::Resolve().Then([] {
         return 5;
      });
      REQUIRE(then_chain.Resolved());
      REQUIRE(then_chain.Value() == 5);

      auto catch_chain =
        Promise<void>::Reject<TestError>("void reject").Catch([](TestError const&) {
           return 11;
        });
      REQUIRE(catch_chain.Resolved());
      REQUIRE(catch_chain.Value() == 11);

      bool finally_called = false;
      auto finally_chain  = Promise<void>::Resolve().Finally([&finally_called] {
         finally_called = true;
      });
      REQUIRE(finally_chain.Resolved());
      REQUIRE(finally_called);
   });
}

TEMPLATE_LIST_TEST_CASE(
  "Promise awaiter counters and exception_ptr reject overload",
  "[Promise][Promise]",
  Matrix::PromiseValueTypes
) {
   using T = TestType;
   RunWithTimeout(2s, [&] {
      auto [source, resolve, reject] = Promise<T>::Create();
      REQUIRE(source.Awaiters() == 0);
      REQUIRE(source.UseCount() == 0);

      auto chained = source.Then([](T const& value) {
         return test_types::BumpValue<T>(value, 1);
      });
      source.WaitAwaited(0);
      REQUIRE(source.Awaiters() == 1);
      REQUIRE(source.UseCount() >= 1);

      REQUIRE((*resolve)(test_types::ValueFromInt<T>(41)));
      REQUIRE_FALSE((*reject)(std::make_exception_ptr(TestError{"ignored"})));
      REQUIRE(chained.Resolved());
      REQUIRE(chained.Value() == test_types::BumpValue<T>(test_types::ValueFromInt<T>(41), 1));
      REQUIRE(source.Awaiters() == 0);

      auto rejected = Promise<T>::Reject(std::make_exception_ptr(TestError{"exception_ptr"}));
      REQUIRE(rejected.Rejected());
      RequireException<TestError>(rejected.Exception());
   });
}

SCENARIO(
  "Promise visits resolver and non-resolver detail variants",
  "[Promise][Promise][Scenario]"
) {
   GIVEN("a non-resolver coroutine promise") {
      RunWithTimeout(2s, [&] {
         auto non_resolver = MakePromise(
           [](int value) -> Promise<int> {
              co_return value + 20;
           },
           2
         );

         REQUIRE(non_resolver.Done());
         REQUIRE(non_resolver.Resolved());
         REQUIRE_FALSE(non_resolver.Rejected());
         REQUIRE(non_resolver.Value() == 22);
         REQUIRE(non_resolver.Exception() == nullptr);

         auto then_chain = non_resolver.Then([](int value) {
            return value + 1;
         });
         REQUIRE(then_chain.Resolved());
         REQUIRE(then_chain.Value() == 23);

         auto catch_passthrough = non_resolver.Catch([](std::exception_ptr const&) {
            return 111;
         });
         REQUIRE(catch_passthrough.Resolved());
         REQUIRE(catch_passthrough.Value() == 22);

         bool final_called = false;
         auto final_chain  = non_resolver.Finally([&final_called] {
            final_called = true;
         });
         REQUIRE(final_chain.Resolved());
         REQUIRE(final_chain.Value() == 22);
         REQUIRE(final_called);
      });
   }

   GIVEN("a resolver-backed promise") {
      RunWithTimeout(2s, [&] {
         auto with_resolver = MakePromise(
           [](Resolve<int> const& resolve, Reject const&, int value) -> Promise<int> {
              REQUIRE(resolve(value + 30));
              co_return;
           },
           3
         );

         with_resolver.WaitDone();
         REQUIRE(with_resolver.Done());
         REQUIRE(with_resolver.Resolved());
         REQUIRE_FALSE(with_resolver.Rejected());
         REQUIRE(with_resolver.Value() == 33);
         REQUIRE(with_resolver.Exception() == nullptr);

         auto then_chain = std::move(with_resolver).Then([](int value) {
            return value + 1;
         });
         REQUIRE(then_chain.Resolved());
         REQUIRE(then_chain.Value() == 34);
      });
   }
}

TEST_CASE("Watcher observes the promise state without owning a handle", "[Promise][Promise]") {
   RunWithTimeout(5s, [] {
      {
         auto [promise, resolve, reject] = Promise<void>::Create();
         (void)reject;

         auto watcher = promise.Watch();
         REQUIRE(watcher.Valid());
         REQUIRE_FALSE(watcher.Done());

         std::atomic<bool> woke{false};
         std::thread       waiter([watcher, &woke] {
            watcher.WaitDone();
            woke.store(true);
         });

         // Resolving the promise wakes a watcher waiting for completion.
         REQUIRE((*resolve)());
         waiter.join();
         REQUIRE(woke.load());
         REQUIRE(watcher.Done());
      }

      {
         // A watcher does not count as an owning handle: dropping the only real handle wakes a
         // watcher waiting for an awaiter (the un-awaited drop is deliberate here).
         promise::SetLogHandler([](promise::LogLevel, std::string_view) {});
         auto [promise, resolve, reject] = Promise<void>::Create();
         (void)reject;

         auto watcher = promise.Watch();

         std::atomic<bool> woke{false};
         std::thread       waiter([watcher, &woke, resolve = std::move(resolve)]() mutable {
            watcher.WaitAwaited(0);
            woke.store(true);
            (*resolve)();
         });

         // Reassigning releases the only handle: the watcher does not keep it alive, so the
         // promise is abandoned and the waiter wakes and completes it.
         promise = Promise<void>::Resolve();
         waiter.join();
         REQUIRE(woke.load());
         promise::SetLogHandler({});
      }
   });
}

TEST_CASE("Promise copy assignment and moved-from copies are safe", "[Promise][Promise]") {
   RunWithTimeout(2s, [] {
      auto source = Promise<int>::Resolve(7);
      auto target = Promise<int>::Resolve(1);

      target = source;
      REQUIRE(target.Resolved());
      REQUIRE(target.Value() == 7);

      // Self-assignment through an alias: the handle must stay intact.
      auto* target_alias = &target;
      target             = *target_alias;
      REQUIRE(target.Resolved());
      REQUIRE(target.Value() == 7);

      target = source;
      REQUIRE(target.Value() == 7);

      Promise<int> moved = std::move(source);
      REQUIRE(moved.Resolved());
      REQUIRE(moved.Value() == 7);

      // `source` now holds a null state: copying, assigning and destroying it must be no-ops.
      Promise<int> copied_empty   = source;
      Promise<int> assigned_empty = Promise<int>::Resolve(3);
      assigned_empty              = source;

      (void)copied_empty;
      (void)assigned_empty;

      Promise<int> self_target = Promise<int>::Resolve(3);
      auto*        self_alias  = &self_target;
      self_target              = std::move(*self_alias);
      REQUIRE(self_target.Resolved());
      REQUIRE(self_target.Value() == 3);
   });
}

TEST_CASE("Default-constructed Watcher is inert and reports done", "[Promise][Promise]") {
   RunWithTimeout(2s, [] {
      Promise<int>::Watcher watcher;
      REQUIRE_FALSE(watcher.Valid());
      REQUIRE_NOTHROW(watcher.WaitAwaited(0));
      REQUIRE_NOTHROW(watcher.WaitDone());
      REQUIRE(watcher.Done());
   });
}
