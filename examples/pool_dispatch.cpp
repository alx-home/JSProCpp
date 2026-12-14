// Dispatching work onto a thread pool, and dropping a dispatch safely.
#include <promise/promise.h>
#include <promise/Pool.h>

#include <iostream>
#include <string_view>

int
main() {
   // Enables diagnostics for the whole program; without it Log() is a no-op.
   promise::Logger logger{};

   promise::Pool<2> pool{"jsprocpp-example"};

   // Library diagnostics go through this handler; the default sink asserts on error-level messages.
   promise::SetLogHandler([](promise::LogLevel level, std::string_view message) {
      std::cout << "(diagnostic " << (level == promise::LogLevel::ERR ? "error" : "info") << ") "
                << message << '\n';
   });

   auto task = pool.Dispatch([] {
      return 21;
   });
   task.WaitDone();

   std::cout << "pool value: " << task.Value() << '\n';

   {
      // Dropping a dispatch is safe: the destructor stops waiting for an awaiter and still waits
      // for the queued work to finish. It also reports a diagnostic, since this is almost always
      // a dropped handle rather than an intentional fire-and-forget.
      auto dropped = pool.Dispatch([] {
         return 0;
      });
      (void)dropped;
   }

   auto after_drop = pool.Dispatch([] {
      return 7;
   });
   after_drop.WaitDone();

   std::cout << "after drop: " << after_drop.Value() << '\n';

   pool.Stop();

   return 0;
}
