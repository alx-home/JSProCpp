#include "../TestCommon.h"

#include <memory>

using Matrix = test_types::Matrix;

TEST_CASE(
  "TestHelper Finally pending void resolved sync handler resolves",
  "[Promise][DeepBranches]"
) {
   RunWithTimeout(2s, [&] {
      auto source = TestHelper::CreatePending<void, true>();
      bool called = false;
      auto chain  = TestHelper::Finally(*source, [&called] {
         called = true;
      });

      source->WaitAwaited(0);
      REQUIRE(TestHelper::Resolve(*source));
      chain.WaitDone();
      REQUIRE(chain.Resolved());
      REQUIRE(called);
   });
}

TEMPLATE_LIST_TEST_CASE(
  "TestHelper mixed awaiters increase use count",
  "[Promise][DeepBranches]",
  Matrix::PromiseValueTypes
) {
   using T = TestType;
   RunWithTimeout(2s, [&] {
      auto pending = TestHelper::CreatePending<T, true>();

      auto id = TestHelper::RegisterAwaitFunction(*pending, [] {});
      REQUIRE(id == 1);
      REQUIRE(TestHelper::await_suspend(*pending, std::noop_coroutine()));
      REQUIRE(TestHelper::UseCount(*pending) == 2);
      REQUIRE(TestHelper::Awaiters(*pending) == 2);
      REQUIRE(TestHelper::Resolve(*pending, test_types::ValueFromInt<T>(2)));
   });
}

TEMPLATE_LIST_TEST_CASE(
  "TestHelper Finally pending value with rejecting async handler rejects",
  "[Promise][DeepBranches]",
  Matrix::PromiseValueTypes
) {
   using T = TestType;
   RunWithTimeout(2s, [&] {
      auto source = TestHelper::CreatePending<T, true>();
      auto chain  = TestHelper::Finally(*source, []() -> Promise<void> {
         throw FinalThenError{"finally async reject value"};
         co_return;
      });

      source->WaitAwaited(0);
      REQUIRE(TestHelper::Resolve(*source, test_types::ValueFromInt<T>(13)));
      chain.WaitDone();
      REQUIRE(chain.Rejected());
      RequireException<FinalThenError>(chain.Exception());
   });
}

TEST_CASE(
  "TestHelper Finally pending void with rejecting async handler rejects",
  "[Promise][DeepBranches]"
) {
   RunWithTimeout(2s, [&] {
      auto source = TestHelper::CreatePending<void, true>();
      auto chain  = TestHelper::Finally(*source, []() -> Promise<void> {
         throw FinalThenError{"finally async reject void"};
         co_return;
      });

      source->WaitAwaited(0);
      REQUIRE(TestHelper::Resolve(*source));
      chain.WaitDone();
      REQUIRE(chain.Rejected());
      RequireException<FinalThenError>(chain.Exception());
   });
}

TEMPLATE_LIST_TEST_CASE(
  "Handle PromiseType GetParent is wired for coroutine-backed promises",
  "[Promise][DeepBranches]",
  Matrix::PromiseValueTypes
) {
   using T = TestType;
   RunWithTimeout(2s, [&] {
      auto detail = TestHelper::CreatePending<T, true>();

      REQUIRE(TestHelper::GetParentFromPromiseType(*detail) == nullptr);
   });
}

TEST_CASE(
  "Handle InitSuspend await_ready and await_suspend are callable",
  "[Promise][DeepBranches]"
) {
   RunWithTimeout(2s, [&] {
      auto detail = TestHelper::CreatePending<void, true>();

      REQUIRE_FALSE(TestHelper::InitSuspendAwaitReady(*detail));
      REQUIRE_NOTHROW(TestHelper::InitSuspendAwaitSuspend(*detail, std::noop_coroutine()));
   });
}

TEMPLATE_LIST_TEST_CASE(
  "TestHelper lock_guard await registration paths execute",
  "[Promise][DeepBranches]",
  Matrix::PromiseValueTypes
) {
   using T = TestType;
   RunWithTimeout(2s, [&] {
      auto pending = TestHelper::CreatePending<T, true>();
      bool called  = false;

      auto id = TestHelper::RegisterAwaitFunctionWithLockGuard(*pending, [&called] {
         called = true;
      });
      REQUIRE(id == 1);
      TestHelper::AwaitSuspendWithLockGuard(*pending, std::noop_coroutine());
      REQUIRE(TestHelper::Awaiters(*pending) == 2);
      REQUIRE_FALSE(TestHelper::UnregisterAwaitFunctionWithLockGuard(*pending, id + 99));
      REQUIRE(TestHelper::UnregisterAwaitFunctionWithLockGuard(*pending, id));
      REQUIRE(TestHelper::Resolve(*pending, test_types::ValueFromInt<T>(125)));
      REQUIRE_FALSE(called);
   });
}

TEMPLATE_LIST_TEST_CASE(
  "TestHelper await registration supports move-only callbacks",
  "[Promise][DeepBranches]",
  Matrix::PromiseValueTypes
) {
   using T = TestType;
   RunWithTimeout(2s, [&] {
      auto pending = TestHelper::CreatePending<T, true>();

      bool registered_called = false;
      int  seen              = 0;

      auto const first_id = TestHelper::RegisterAwaitFunction(
        *pending, [payload = std::make_unique<int>(41), &registered_called, &seen]() mutable {
           registered_called = true;
           REQUIRE(payload != nullptr);
           seen = *payload;
           payload.reset();
        }
      );
      REQUIRE(first_id == 1);

      auto const second_id = TestHelper::RegisterAwaitFunction(
        *pending, [payload = std::make_unique<int>(99)]() mutable {
           payload.reset();
           FAIL("unregistered move-only await callback must not run");
        }
      );
      REQUIRE(second_id == 2);

      REQUIRE(TestHelper::UnregisterAwaitFunction(*pending, second_id));
      REQUIRE_FALSE(TestHelper::UnregisterAwaitFunction(*pending, second_id));

      REQUIRE(TestHelper::Resolve(*pending, test_types::ValueFromInt<T>(3)));
      REQUIRE(registered_called);
      REQUIRE(seen == 41);
   });
}

TEMPLATE_LIST_TEST_CASE(
  "TestHelper lock_guard unregistration supports move-only callbacks",
  "[Promise][DeepBranches]",
  Matrix::PromiseValueTypes
) {
   using T = TestType;
   RunWithTimeout(2s, [&] {
      auto pending = TestHelper::CreatePending<T, true>();
      bool called  = false;

      auto const id = TestHelper::RegisterAwaitFunctionWithLockGuard(
        *pending, [token = std::make_unique<int>(7), &called]() mutable {
           called = token != nullptr && *token == 7;
        }
      );

      REQUIRE(id == 1);
      REQUIRE(TestHelper::UnregisterAwaitFunctionWithLockGuard(*pending, id));
      REQUIRE(TestHelper::Resolve(*pending, test_types::ValueFromInt<T>(12)));
      REQUIRE_FALSE(called);
   });
}

TEMPLATE_LIST_TEST_CASE(
  "TestHelper lock_guard registration executes move-only callbacks",
  "[Promise][DeepBranches]",
  Matrix::PromiseValueTypes
) {
   using T = TestType;
   RunWithTimeout(2s, [&] {
      auto pending = TestHelper::CreatePending<T, true>();

      bool called = false;
      int  seen   = 0;

      auto const id = TestHelper::RegisterAwaitFunctionWithLockGuard(
        *pending, [token = std::make_unique<int>(77), &called, &seen]() mutable {
           called = true;
           REQUIRE(token != nullptr);
           seen = *token;
           token.reset();
        }
      );

      REQUIRE(id == 1);
      REQUIRE(TestHelper::Resolve(*pending, test_types::ValueFromInt<T>(21)));
      REQUIRE(called);
      REQUIRE(seen == 77);
   });
}
