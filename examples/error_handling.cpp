// Then / Catch / Finally, including a rejection recovered by Catch.
#include <promise/promise.h>

#include <iostream>
#include <stdexcept>

int
main() {
   bool cleaned = false;

   // Coroutine bodies are created through Promise (or MakePromise); calling a coroutine function
   // directly returns a Promise handle that starts lazily on first use (here, through Catch).
   auto failing = Promise{[]() -> Promise<int> {
      throw std::runtime_error{"boom"};
      co_return 0;
   }};

   auto recovered = failing
                      .Catch([](std::exception_ptr) {
                         return -1;
                      })
                      .Then([](int value) {
                         return value == -1 ? 42 : value;
                      })
                      .Finally([&cleaned]() {
                         cleaned = true;
                      });

   recovered.WaitDone();

   std::cout << "value: " << recovered.Value() << ", cleaned: " << std::boolalpha << cleaned
             << '\n';

   return 0;
}
