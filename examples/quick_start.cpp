// Minimal promise chain: create, transform, inspect.
#include <promise/promise.h>

#include <iostream>

int
main() {
   WPromise demo{[]() -> Promise<int> {
      co_return 21;
   }};

   auto doubled = demo.Then([](int value) {
      return value * 2;
   });

   doubled.WaitDone();

   std::cout << "answer: " << doubled.Value() << '\n';

   return 0;
}
