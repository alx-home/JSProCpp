#include "../TestCommon.h"

#include <string>
#include <utility>
#include <vector>

namespace {
/** @brief Captures library diagnostics for the duration of a test. */
class LogCapture {
public:
   using Entry = std::pair<promise::LogLevel, std::string>;

   LogCapture() {
      promise::SetLogHandler([this](promise::LogLevel level, std::string_view message) {
         entries.emplace_back(level, std::string{message});
      });
   }

   ~LogCapture() { promise::SetLogHandler({}); }

   LogCapture(LogCapture const&)            = delete;
   LogCapture& operator=(LogCapture const&) = delete;

   std::vector<Entry> entries{};
};
}  // namespace

TEST_CASE("Dropping an un-awaited promise reports an error diagnostic", "[Promise][Diagnostics]") {
   RunWithTimeout(5s, [] {
      LogCapture capture;

      promise::Pool<1> pool{"diagnostic-dispatch"};
      {
         // The no-arg Dispatch overload keeps its worker waiting for the promise to be awaited or
         // abandoned, so the handle is guaranteed to still be pending when it is dropped here.
         // (Dispatching a callable would let the worker resolve the promise concurrently, making
         // the abandonment diagnostic racy.)
         auto dropped = pool.Dispatch();
         (void)dropped;
      }

      pool.Stop();

      REQUIRE_FALSE(capture.entries.empty());
      REQUIRE(capture.entries.front().first == promise::LogLevel::ERR);
      REQUIRE(capture.entries.front().second.find("never been awaited") != std::string::npos);
   });
}

TEST_CASE("Detached chains do not report a diagnostic", "[Promise][Diagnostics]") {
   RunWithTimeout(5s, [] {
      LogCapture capture;

      auto [promise, resolve, reject] = promise::Create<int>();
      (void)reject;

      std::move(promise).Detach();
      REQUIRE((*resolve)(1));

      REQUIRE(capture.entries.empty());
   });
}

TEST_CASE("Info diagnostics reach the handler and are never fatal", "[Promise][Diagnostics]") {
   RunWithTimeout(5s, [] {
      LogCapture capture;

      REQUIRE_NOTHROW(promise::Log(promise::LogLevel::INFO, "informational message"));

      REQUIRE(capture.entries.size() == 1);
      REQUIRE(capture.entries.front().first == promise::LogLevel::INFO);
      REQUIRE(capture.entries.front().second == "informational message");
   });
}

TEST_CASE(
  "Restoring the default handler keeps info diagnostics non-fatal",
  "[Promise][Diagnostics]"
) {
   RunWithTimeout(5s, [] {
      promise::SetLogHandler([](promise::LogLevel, std::string_view) {});
      promise::SetLogHandler({});

      // The default sink asserts on error-level messages, so only the info path is checked here.
      REQUIRE_NOTHROW(promise::Log(promise::LogLevel::INFO, "default sink"));
   });
}

TEST_CASE("OnAbandon fires only when the last handle is dropped", "[Promise][Diagnostics]") {
   RunWithTimeout(5s, [] {
      LogCapture capture;

      auto [promise, resolve, reject] = Promise<void>::Create();
      (void)reject;

      int  calls          = 0;
      bool abandoned_flag = false;

      promise.OnAbandon([&](bool abandoned) {
         ++calls;
         abandoned_flag = abandoned;
         REQUIRE((*resolve)());
      });

      {
         auto copy = promise;
         REQUIRE(calls == 0);
      }

      // Dropping a copy must not abandon: another owning handle still exists.
      REQUIRE(calls == 0);
      REQUIRE(capture.entries.empty());

      {
         auto last = std::move(promise);
         REQUIRE(last.Done() == false);
      }

      REQUIRE(calls == 1);
      REQUIRE(abandoned_flag);
      REQUIRE(capture.entries.empty());
   });
}

TEST_CASE("OnAbandon handler replacement and clearing", "[Promise][Diagnostics]") {
   RunWithTimeout(5s, [] {
      LogCapture capture;

      auto [promise, resolve, reject] = Promise<void>::Create();
      (void)reject;

      int first_calls  = 0;
      int second_calls = 0;

      promise.OnAbandon([&](bool) {
         ++first_calls;
      });
      promise.OnAbandon([&](bool abandoned) {
         ++second_calls;
         REQUIRE(abandoned);
         (*resolve)();
      });

      {
         auto dropped = std::move(promise);
      }

      REQUIRE(first_calls == 0);
      REQUIRE(second_calls == 1);
      REQUIRE(capture.entries.empty());

      // Clearing the handler removes it: dropping the last handle is reported as a dropped
      // promise again. Resolve from another thread so the destructor's wait completes.
      auto [cleared, cleared_resolve, cleared_reject] = Promise<void>::Create();
      (void)cleared_resolve;
      int cleared_calls = 0;
      cleared.OnAbandon([&](bool) {
         ++cleared_calls;
      });
      cleared.OnAbandon({});

      std::thread resolver([&] {
         std::this_thread::sleep_for(10ms);
         (*cleared_reject)(std::make_exception_ptr(TestError{"resolved after drop"}));
      });

      {
         auto dropped = std::move(cleared);
      }

      resolver.join();

      REQUIRE(cleared_calls == 0);
      REQUIRE_FALSE(capture.entries.empty());
      REQUIRE(capture.entries.back().first == promise::LogLevel::ERR);
   });
}

TEST_CASE("OnAbandon explicit Cancel passes abandoned=false", "[Promise][Diagnostics]") {
   RunWithTimeout(5s, [] {
      LogCapture capture;

      auto [promise, resolve, reject] = Promise<void>::Create();
      (void)resolve;

      int  calls          = 0;
      bool abandoned_flag = true;

      promise.OnAbandon([&](bool abandoned) {
         ++calls;
         abandoned_flag = abandoned;
         (*reject)(std::make_exception_ptr(TestError{"cancelled"}));
      });

      promise.Cancel();

      REQUIRE(calls == 1);
      REQUIRE_FALSE(abandoned_flag);
      REQUIRE(promise.Done());
      REQUIRE(promise.Rejected());
      RequireException<TestError>(promise.Exception());

      // Dropping the now-completed handle does not invoke the handler again.
      {
         auto dropped = std::move(promise);
      }

      REQUIRE(calls == 1);
      REQUIRE(capture.entries.empty());
   });
}

TEST_CASE("OnAbandon handler exceptions are contained", "[Promise][Diagnostics]") {
   RunWithTimeout(5s, [] {
      LogCapture capture;

      auto [promise, resolve, reject] = Promise<void>::Create();
      (void)resolve;

      int calls = 0;
      promise.OnAbandon([&](bool) {
         ++calls;
         // Complete the promise first: the handler must make sure the destructor's wait ends.
         (*reject)(std::make_exception_ptr(TestError{"handler rejection"}));
         throw TestError{"handler failure"};
      });

      REQUIRE_NOTHROW([&] {
         auto dropped = std::move(promise);
      }());

      REQUIRE(calls == 1);
      // The rejector was already used by the handler.
      REQUIRE_FALSE((*reject)(std::make_exception_ptr(TestError{"ignored"})));
      REQUIRE(capture.entries.empty());

      // Explicit Cancel() also contains handler exceptions.
      auto [pending2, resolve2, reject2] = Promise<void>::Create();
      (void)resolve2;
      int cancel_calls = 0;
      pending2.OnAbandon([&](bool) {
         ++cancel_calls;
         (*reject2)(std::make_exception_ptr(TestError{"cancel handler"}));
         throw TestError{"cancel handler failure"};
      });

      REQUIRE_NOTHROW(pending2.Cancel());
      REQUIRE(cancel_calls == 1);
      REQUIRE(pending2.Done());
      REQUIRE(pending2.Rejected());
      RequireException<TestError>(pending2.Exception());
   });
}

TEST_CASE("Detach on a copy exempts the promise from abandonment", "[Promise][Diagnostics]") {
   RunWithTimeout(5s, [] {
      LogCapture capture;

      auto [promise, resolve, reject] = Promise<void>::Create();
      (void)reject;
      auto watcher = promise.Watch();

      auto copy = promise;
      std::move(copy).Detach();

      // Reassigning releases the last remaining real handle. The promise was explicitly detached,
      // so this must neither abandon it nor report it: it runs fire-and-forget until it completes.
      promise = Promise<void>::Resolve();
      REQUIRE_FALSE(watcher.Done());
      REQUIRE(capture.entries.empty());

      REQUIRE((*resolve)());
      REQUIRE(watcher.Done());
      REQUIRE(capture.entries.empty());
   });
}

TEST_CASE(
  "Detach on a copy of an OnAbandon promise leaves the remaining handle pending",
  "[Promise][Diagnostics]"
) {
   RunWithTimeout(5s, [] {
      LogCapture capture;

      auto [promise, resolve, reject] = Promise<void>::Create();
      (void)reject;

      int  calls          = 0;
      bool abandoned_flag = true;
      promise.OnAbandon([&](bool abandoned) {
         ++calls;
         abandoned_flag = abandoned;
         (*resolve)();
      });

      auto copy = promise;
      std::move(copy).Detach();

      // `promise` is still alive: detaching one copy must neither cancel it nor invoke the handler.
      REQUIRE(calls == 0);
      REQUIRE_FALSE(promise.Done());
      REQUIRE_FALSE(promise.Rejected());

      REQUIRE((*resolve)());
      REQUIRE(promise.Done());
      REQUIRE(promise.Resolved());
      REQUIRE(calls == 0);
      REQUIRE(abandoned_flag);
      REQUIRE(capture.entries.empty());
   });
}

TEST_CASE(
  "Detach on a cancellation-aware promise cancels it explicitly",
  "[Promise][Diagnostics]"
) {
   RunWithTimeout(5s, [] {
      LogCapture capture;

      auto [promise, resolve, reject] = Promise<void>::Create();
      (void)resolve;

      int  calls          = 0;
      bool abandoned_flag = true;

      promise.OnAbandon([&](bool abandoned) {
         ++calls;
         abandoned_flag = abandoned;
         (*reject)(std::make_exception_ptr(TestError{"detached cancellation"}));
      });

      // No continuation consumes the promise: Detach() cancels it explicitly instead of leaving
      // the underlying operation to acquire a resource nobody will release.
      std::move(promise).Detach();

      REQUIRE(calls == 1);
      REQUIRE_FALSE(abandoned_flag);
      REQUIRE(capture.entries.empty());
   });
}

TEST_CASE(
  "Rvalue Then consumes the source handle without abandoning it",
  "[Promise][Diagnostics]"
) {
   RunWithTimeout(5s, [] {
      LogCapture capture;

      auto [source, resolve, reject] = Promise<int>::Create();
      (void)reject;

      int abandon_calls = 0;
      source.OnAbandon([&](bool) {
         ++abandon_calls;
         (*resolve)(0);
      });

      auto extra = source;

      auto chained = std::move(source).Then([](int value) {
         return value + 1;
      });

      // `source` was consumed by the rvalue chain (detached): dropping the remaining copy is not
      // an abandonment and the continuation must still receive the resolved value.
      extra = Promise<int>::Resolve(0);
      REQUIRE(abandon_calls == 0);
      REQUIRE_FALSE(chained.Done());

      REQUIRE((*resolve)(41));
      chained.WaitDone();
      REQUIRE(chained.Resolved());
      REQUIRE(chained.Value() == 42);
      REQUIRE(abandon_calls == 0);
      REQUIRE(capture.entries.empty());
   });
}

TEST_CASE("Cancel without an abandon handler is a no-op", "[Promise][Diagnostics]") {
   RunWithTimeout(5s, [] {
      LogCapture capture;

      auto [promise, resolve, reject] = Promise<void>::Create();
      (void)resolve;

      // No OnAbandon handler is registered: Cancel() must not complete the promise nor mark it as
      // cancellation-aware.
      promise.Cancel();
      REQUIRE_FALSE(promise.Done());

      std::thread resolver([&] {
         std::this_thread::sleep_for(10ms);
         (*reject)(std::make_exception_ptr(TestError{"rejected after cancel"}));
      });

      {
         // Dropping the last handle still reports the never-awaited promise.
         auto dropped = std::move(promise);
      }

      resolver.join();

      REQUIRE_FALSE(capture.entries.empty());
      REQUIRE(capture.entries.back().first == promise::LogLevel::ERR);
      REQUIRE(capture.entries.back().second.find("never been awaited") != std::string::npos);
   });
}
