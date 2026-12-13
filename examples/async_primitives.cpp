// Coroutine-friendly mutex: two coroutines serialize access to a shared counter.
#include <promise/promise.h>
#include <promise/Mutex.h>

#include <functional>
#include <string>

int
main() {
   // Enables diagnostics for the whole program; without it Log() is a no-op.
   promise::Logger logger{};

   promise::Mutex mutex;
   int            total = 0;

   auto worker = [&total](promise::Mutex& mutex, int step) -> Promise<void> {
      promise::LockGuard guard{mutex};
      co_await guard.Lock();

      total += step;
      co_return;
   };

   auto first  = MakePromise(worker, std::ref(mutex), 1);
   auto second = MakePromise(worker, std::ref(mutex), 2);

   first.WaitDone();
   second.WaitDone();

   // Info-level diagnostics are non-fatal; the default sink prints "[jsprocpp][info] ...".
   promise::Log(promise::LogLevel::INFO, "total: " + std::to_string(total));

   return 0;
}
