#include "../TestCommon.h"

TEST_CASE("Dropping an un-awaited dispatch does not wedge the pool", "[Pool][Lifetime]") {
   RunWithTimeout(5s, [] {
      // The drop below is deliberate; keep the expected diagnostic out of the test output.
      promise::SetLogHandler([](promise::LogLevel, std::string_view) {});

      promise::Pool<1> pool{"dropped-dispatch"};

      {
         // The no-arg Dispatch waits for an awaiter before resolving so the continuation is
         // guaranteed to run on the worker thread. Nobody will await this handle.
         auto dropped = pool.Dispatch();
         (void)dropped;
      }

      // A single-worker pool must still be able to run the next task.
      auto next = pool.Dispatch([] {
         return 2;
      });
      next.WaitDone();

      REQUIRE(next.Resolved());
      REQUIRE(next.Value() == 2);

      pool.Stop();
      promise::SetLogHandler({});
   });
}

TEST_CASE("Detaching a no-arg dispatch does not wedge the pool", "[Pool][Lifetime]") {
   RunWithTimeout(5s, [] {
      promise::Pool<1> pool{"detached-dispatch"};

      pool.Dispatch().Detach();

      auto next = pool.Dispatch([] {
         return 3;
      });
      next.WaitDone();

      REQUIRE(next.Resolved());
      REQUIRE(next.Value() == 3);

      pool.Stop();
   });
}

TEST_CASE("Dropping an awaited dispatch keeps running on the worker thread", "[Pool][Lifetime]") {
   RunWithTimeout(5s, [] {
      promise::Pool<1> pool{"awaited-dispatch"};
      auto const       worker_id = pool.ThreadIds().front();

      auto hop = WPromise{[&pool]() -> Promise<std::thread::id> {
         auto nested = pool.Dispatch();
         co_await nested;

         REQUIRE(nested.Resolved());
         co_return std::this_thread::get_id();
      }};

      hop.WaitDone();

      REQUIRE(hop.Resolved());
      REQUIRE(hop.Value() == worker_id);

      pool.Stop();
   });
}
