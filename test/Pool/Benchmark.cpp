#include "../TestCommon.h"

#include <catch2/benchmark/catch_benchmark.hpp>
#include <condition_variable>
#include <mutex>
#include <vector>

#if JSPROCPP_HAS_CPPCORO_BENCHMARK
#   include <cppcoro/static_thread_pool.hpp>
#   include <cppcoro/sync_wait.hpp>
#   include <cppcoro/task.hpp>
#   include <cppcoro/when_all.hpp>
#endif

TEST_CASE("Pool benchmark: JSProCpp vs std::promise", "[Pool][benchmark]") {
   constexpr int iterations = 2000;
   constexpr int batch_size = 200;
   constexpr int pool_size  = 4;
   int           result     = iterations;

   // Benchmarks deliberately discard some dispatch handles; silence the expected drop diagnostics.
   promise::SetLogHandler([](promise::LogLevel, std::string_view) {});

   {
      promise::Pool<pool_size> pool{"bench-jsprocpp"};

      BENCHMARK("JSProCpp Pool Dispatch<int>") {
         WPromise all_tasks = [&]() -> Promise<int> {
            int sum = 0;

            for (int i = 0; i < iterations; i += batch_size) {
               std::vector<WPromise<int>> tasks;
               tasks.reserve(batch_size);

               for (int j = 0; j < batch_size; ++j) {
                  tasks.emplace_back(pool.Dispatch([] { return 1; }));
               }

               auto values = co_await promise::All(std::move(tasks));
               for (auto const value : values) {
                  sum += value;
               }
            }

            co_return sum;
         };

         all_tasks.WaitDone();
         if (all_tasks.Rejected()) {
            std::rethrow_exception(all_tasks.Exception());
         }

         auto sum = all_tasks.Value();
         REQUIRE((sum == result));
         result = sum;
      };

      pool.Stop();
   }

   ::Pool<false, pool_size> pool{"bench-std-future"};
   BENCHMARK("std::mutex/std::condition_variable using same Pool") {
      int sum = 0;

      for (int i = 0; i < iterations; i += batch_size) {
         std::vector<int> values{};
         values.reserve(batch_size);

         std::mutex              mutex;
         std::condition_variable cv;
         int                     pending = batch_size;

         for (int j = 0; j < batch_size; ++j) {
            (void)pool.Dispatch([&values, &mutex, &cv, &pending] {
               {
                  std::lock_guard<std::mutex> lock{mutex};
                  values.emplace_back(1);
                  --pending;
               }

               cv.notify_one();
            });
         }

         std::unique_lock<std::mutex> lock{mutex};
         cv.wait(lock, [&pending] { return pending == 0; });

         for (auto const value : values) {
            sum += value;
         }
      }

      REQUIRE(sum == result);
      result = sum;
   };

#if JSPROCPP_HAS_CPPCORO_BENCHMARK
   BENCHMARK("cppcoro::task + when_all + static_thread_pool") {
      cppcoro::static_thread_pool thread_pool{pool_size};

      auto make_task = [&thread_pool]() -> cppcoro::task<int> {
         co_await thread_pool.schedule();
         co_return 1;
      };

      auto run_batches = [&]() -> cppcoro::task<int> {
         int sum = 0;

         for (int i = 0; i < iterations; i += batch_size) {
            std::vector<cppcoro::task<int>> tasks;
            tasks.reserve(batch_size);

            for (int j = 0; j < batch_size; ++j) {
               tasks.emplace_back(make_task());
            }

            auto values = co_await cppcoro::when_all(std::move(tasks));
            for (auto const value : values) {
               sum += value;
            }
         }

         co_return sum;
      };

      auto sum = cppcoro::sync_wait(run_batches());
      REQUIRE(sum == result);
      result = sum;
   };
#else
   WARN("cppcoro benchmark skipped: cppcoro is disabled by CMake configuration");
#endif

   pool.Stop();
   promise::SetLogHandler({});
}
