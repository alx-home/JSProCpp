#include "../TestCommon.h"

namespace {

struct ThrowingMoveProbe {
   static inline bool throw_on_move{false};

   ThrowingMoveProbe()                         = default;
   ThrowingMoveProbe(ThrowingMoveProbe const&) = default;
   ThrowingMoveProbe(ThrowingMoveProbe&&) {
      if (throw_on_move) {
         throw TestError("move construction failed");
      }
   }
};

struct ForwardProbe {
   int value_{0};

   static inline int copy_constructed{0};
   static inline int move_constructed{0};

   explicit ForwardProbe(int value)
      : value_(value) {}

   ForwardProbe(ForwardProbe const& other)
      : value_(other.value_) {
      ++copy_constructed;
   }

   ForwardProbe(ForwardProbe&& other) noexcept
      : value_(other.value_) {
      ++move_constructed;
      other.value_ = -1;
   }

   static void Reset() {
      copy_constructed = 0;
      move_constructed = 0;
   }
};

// struct MoveOnlyToUniquePtr {
//    std::unique_ptr<int> payload_;

//    explicit MoveOnlyToUniquePtr(int value)
//       : payload_(std::make_unique<int>(value)) {}

//    MoveOnlyToUniquePtr(MoveOnlyToUniquePtr&&) noexcept            = default;
//    MoveOnlyToUniquePtr& operator=(MoveOnlyToUniquePtr&&) noexcept = default;
//    MoveOnlyToUniquePtr(MoveOnlyToUniquePtr const&)                = delete;
//    MoveOnlyToUniquePtr& operator=(MoveOnlyToUniquePtr const&)     = delete;

//    operator std::unique_ptr<int>() && { return std::move(payload_); }
// };

}  // namespace

TEST_CASE("Resolve<void> bool reflects resolver completion", "[Promise][Resolve]") {
   RunWithTimeout(2s, [&] {
      auto [promise, resolve, reject] = promise::Create<void>();

      REQUIRE_FALSE(static_cast<bool>(*resolve));
      REQUIRE((*resolve)());
      REQUIRE(static_cast<bool>(*resolve));
      REQUIRE_FALSE((*resolve)());
      REQUIRE_FALSE((*reject)(std::make_exception_ptr(TestError{"ignored"})));

      REQUIRE(promise.Resolved());
   });
}

TEST_CASE("Resolve<T> forwards rvalues without copying", "[Promise][Resolve]") {
   RunWithTimeout(2s, [&] {
      auto [promise, resolve, reject] = promise::Create<ForwardProbe>();
      ForwardProbe::Reset();

      ForwardProbe value{27};

      REQUIRE((*resolve)(std::move(value)));
      REQUIRE_FALSE((*reject)(std::make_exception_ptr(TestError{"ignored"})));

      REQUIRE(promise.Resolved());
      REQUIRE(promise.Value().value_ == 27);
      REQUIRE(ForwardProbe::copy_constructed == 0);
      REQUIRE(ForwardProbe::move_constructed >= 1);
      REQUIRE(value.value_ == -1);
   });
}

TEST_CASE("Rejecting a void resolver completes without deadlocking", "[Promise][Resolve]") {
   RunWithTimeout(2s, [&] {
      auto [promise, resolve, reject] = promise::Create<void>();

      REQUIRE_FALSE(promise.Done());
      REQUIRE((*reject)(std::make_exception_ptr(TestError{"boom"})));

      REQUIRE(promise.Done());
      REQUIRE(promise.Rejected());
      RequireException<TestError>(promise.Exception());
      REQUIRE(static_cast<bool>(*resolve));
      REQUIRE_FALSE((*resolve)());
      REQUIRE_FALSE((*reject)(std::make_exception_ptr(TestError{"again"})));
   });
}

TEST_CASE("Resolve<void>::operator bool survives promise destruction", "[Promise][Resolve]") {
   RunWithTimeout(2s, [&] {
      std::shared_ptr<promise::Resolve<void>> resolve{};
      std::shared_ptr<promise::Reject>        reject{};
      {
         auto [promise, resolver, rejector] = promise::Create<void>();
         resolve                            = std::move(resolver);
         reject                             = std::move(rejector);
         REQUIRE((*resolve)());
      }

      REQUIRE(static_cast<bool>(*resolve));
   });
}

TEST_CASE("A throwing value constructor leaves the resolver usable", "[Promise][Resolve]") {
   RunWithTimeout(2s, [&] {
      auto [promise, resolve, reject] = promise::Create<ThrowingMoveProbe>();
      ThrowingMoveProbe value{};

      ThrowingMoveProbe::throw_on_move = true;
      REQUIRE_THROWS_AS((*resolve)(std::move(value)), TestError);
      ThrowingMoveProbe::throw_on_move = false;

      REQUIRE_FALSE(promise.Done());
      REQUIRE_FALSE(static_cast<bool>(*resolve));
      REQUIRE((*reject)(std::make_exception_ptr(TestError{"rejected afterwards"})));
      REQUIRE(promise.Rejected());
      RequireException<TestError>(promise.Exception());
   });
}

TEST_CASE("Resolve<T> accepts implicit const char* conversion", "[Promise][Resolve]") {
   RunWithTimeout(2s, [&] {
      auto [promise, resolve, reject] = promise::Create<std::string>();

      REQUIRE((*resolve)("converted value"));
      REQUIRE_FALSE((*reject)(std::make_exception_ptr(TestError{"ignored"})));

      REQUIRE(promise.Resolved());
      REQUIRE(promise.Value() == "converted value");
   });
}

TEST_CASE(
  "Coroutines returning std::exception_ptr keep the value separate from failures",
  "[Promise][Resolve]"
) {
   RunWithTimeout(2s, [&] {
      auto returned = Promise<std::exception_ptr>{[]() -> Promise<std::exception_ptr> {
         co_return std::make_exception_ptr(TestError{"value payload"});
      }};

      REQUIRE(returned.Resolved());
      REQUIRE(returned.Value() != nullptr);
      RequireException<TestError>(returned.Value());

      auto thrown = Promise<std::exception_ptr>{[]() -> Promise<std::exception_ptr> {
         throw TestError{"coroutine failure"};
         co_return std::exception_ptr{};
      }};

      REQUIRE(thrown.Rejected());
      RequireException<TestError>(thrown.Exception());
   });
}

// TEST_CASE("Resolve<T> supports move-only convertible arguments", "[Promise][Resolve]") {
//    auto [promise, resolve, reject] = promise::Create<std::unique_ptr<int>>();

//    MoveOnlyToUniquePtr value{42};

//    REQUIRE((*resolve)(std::move(value)));
//    REQUIRE_FALSE((*reject)(std::make_exception_ptr(TestError{"ignored"})));

//    REQUIRE(promise.Resolved());
//    REQUIRE(value.payload_ == nullptr);
//    REQUIRE(promise.Value() != nullptr);
//    REQUIRE(*promise.Value() == 42);
// }
