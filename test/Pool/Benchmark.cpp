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
                  tasks.emplace_back(pool.Dispatch([] {
                     return 1;
                  }));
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

   // The mutex, condition variable and result buffer must outlive the dispatched work: a worker
   // reaches `notify_one()` after releasing the lock, by which time this benchmark invocation may
   // already have returned. Sharing them through a shared_ptr keeps them alive instead of letting
   // TSan (rightly) report a use-after-scope on the stack frame.
   struct SharedState {
      std::mutex              mutex;
      std::condition_variable cv;
      std::vector<int>        values{};
      int                     pending{0};
   };

   auto const shared = std::make_shared<SharedState>();

   BENCHMARK("std::mutex/std::condition_variable using same Pool") {
      int sum = 0;

      for (int i = 0; i < iterations; i += batch_size) {
         {
            std::lock_guard<std::mutex> const lock{shared->mutex};
            shared->values.clear();
            shared->values.reserve(batch_size);
            shared->pending = batch_size;
         }

         for (int j = 0; j < batch_size; ++j) {
            (void)pool.Dispatch([shared] {
               {
                  std::lock_guard<std::mutex> const lock{shared->mutex};
                  shared->values.emplace_back(1);
                  --shared->pending;
               }

               shared->cv.notify_one();
            });
         }

         std::unique_lock<std::mutex> lock{shared->mutex};
         shared->cv.wait(lock, [shared] {
            return shared->pending == 0;
         });

         for (auto const value : shared->values) {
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
