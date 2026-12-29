<p align="center">
    <a style="text-decoration: none; display: inline-block;" href="https://github.com/alx-home/JSProCpp/actions/workflows/build.yml">
        <img alt="Build" src="https://github.com/alx-home/JSProCpp/actions/workflows/build.yml/badge.svg">
    </a>
    <a style="text-decoration: none; display: inline-block;" href="https://github.com/alx-home/JSProCpp/actions/workflows/pr-tests.yml">
        <img alt="PR Tests" src="https://github.com/alx-home/JSProCpp/actions/workflows/pr-tests.yml/badge.svg">
    </a>
    <a style="text-decoration: none; display: inline-block;" href="https://github.com/alx-home/JSProCpp/actions/workflows/ci-guard.yml">
        <img alt="CI guard" src="https://github.com/alx-home/JSProCpp/actions/workflows/ci-guard.yml/badge.svg">
    </a>
</p>
<p align="center">
    <a style="text-decoration: none; display: inline-block;" href="https://codecov.io/gh/alx-home/JSProCpp">
        <img alt="Codecov" src="https://codecov.io/gh/alx-home/JSProCpp/graph/badge.svg?token=EZ2H8YUFZE">
    </a>
    <a style="text-decoration: none; display: inline-block;" href="https://sonarqube.alex-home.fr/dashboard?id=alx-home_JSProCpp_e0c87539-310c-4199-b3fc-07405ec32e17">
        <img alt="Quality Gate Status" src="https://sonarqube.alex-home.fr/api/project_badges/measure?project=alx-home_JSProCpp_e0c87539-310c-4199-b3fc-07405ec32e17&metric=alert_status">
    </a>
    <a style="text-decoration: none; display: inline-block;" href="https://sonarqube.alex-home.fr/dashboard?id=alx-home_JSProCpp_e0c87539-310c-4199-b3fc-07405ec32e17">
        <img alt="Coverage" src="https://sonarqube.alex-home.fr/api/project_badges/measure?project=alx-home_JSProCpp_e0c87539-310c-4199-b3fc-07405ec32e17&metric=coverage">
    </a>
    <a style="text-decoration: none; display: inline-block;" href="https://sonarqube.alex-home.fr/dashboard?id=alx-home_JSProCpp_e0c87539-310c-4199-b3fc-07405ec32e17">
        <img alt="Duplicated Lines (%)" src="https://sonarqube.alex-home.fr/api/project_badges/measure?project=alx-home_JSProCpp_e0c87539-310c-4199-b3fc-07405ec32e17&metric=duplicated_lines_density">
    </a>
    <a style="text-decoration: none; display: inline-block;" href="https://sonarqube.alex-home.fr/dashboard?id=alx-home_JSProCpp_e0c87539-310c-4199-b3fc-07405ec32e17">
        <img alt="Security Hotspots" src="https://sonarqube.alex-home.fr/api/project_badges/measure?project=alx-home_JSProCpp_e0c87539-310c-4199-b3fc-07405ec32e17&metric=security_hotspots">
    </a>
    <a style="text-decoration: none; display: inline-block;" href="https://sonarqube.alex-home.fr/dashboard?id=alx-home_JSProCpp_e0c87539-310c-4199-b3fc-07405ec32e17">
        <img alt="Security Issues" src="https://sonarqube.alex-home.fr/api/project_badges/measure?project=alx-home_JSProCpp_e0c87539-310c-4199-b3fc-07405ec32e17&metric=software_quality_security_issues">
    </a>
    <a style="text-decoration: none; display: inline-block;" href="https://sonarqube.alex-home.fr/dashboard?id=alx-home_JSProCpp_e0c87539-310c-4199-b3fc-07405ec32e17">
        <img alt="Reliability Rating" src="https://sonarqube.alex-home.fr/api/project_badges/measure?project=alx-home_JSProCpp_e0c87539-310c-4199-b3fc-07405ec32e17&metric=software_quality_reliability_rating">
    </a>
    <a style="text-decoration: none; display: inline-block;" href="https://sonarqube.alex-home.fr/dashboard?id=alx-home_JSProCpp_e0c87539-310c-4199-b3fc-07405ec32e17">
        <img alt="Reliability" src="https://sonarqube.alex-home.fr/api/project_badges/measure?project=alx-home_JSProCpp_e0c87539-310c-4199-b3fc-07405ec32e17&metric=sqale_rating">
    </a>
</p>

<p align="center">
    <img src=".github/logo.svg" alt="alx-home JSProCpp logo" width="560">
</p>

<h1 align="center">alx-home JSProCpp</h1>

<p align="center">
    <strong>JavaScript-style promises for modern C++23 - coroutine-native, thread-safe, and built for expressive async code.</strong>
</p>

<p align="center">
    <a href="https://github.com/alx-home/JSProCpp/wiki"><strong>Documentation wiki</strong></a> &middot;
    <a href="https://github.com/alx-home/JSProCpp/wiki#quick-start"><strong>Quick start</strong></a> &middot;
    <a href="examples"><strong>Examples</strong></a> &middot;
    <a href="https://github.com/alx-home/JSProCpp_exemples"><strong>Larger example repo</strong></a>
</p>

<p align="center">
    <code>C++23</code> &middot; <code>Windows</code> &middot; <code>Linux</code> &middot; <code>CMake 3.20+</code> &middot; <code>MIT</code>
</p>

**Write async C++ like JavaScript.** `Promise<T>` is the coroutine return type and the owning handle, `co_await` and `Then`/`Catch`/`Finally` are first-class, and the same library gives you a thread pool, an ordered message queue, a coroutine-friendly mutex and condition-variable style coordination - all without hidden threads or timers per promise.

## A promise in 10 lines

```cpp
#include <promise/promise.h>

int main() {
   Promise chain{[]() -> Promise<int> {
      co_return 21;
   }};

   auto doubled = chain.Then([](int value) { return value * 2; });
   doubled.WaitDone();

   return doubled.Value() == 42 ? 0 : 1;
}
```

That is the whole loop: create a coroutine, chain a synchronous step, inspect the result. No executor algebra, no custom awaitable boilerplate, no wrapper type to choose.

## Why it stands out

| Spotlight | What you get |
| --- | --- |
| **JS-style API** | `Then`, `Catch`, `Finally`, chaining, composition, lambda captures kept alive until completion. |
| **Coroutine-native** | `Promise<T>` works as a coroutine return type and as an owning, awaitable handle; `co_await` integrates directly with the promise state machine. |
| **Thread-safe** | Resolve, reject, chain and await from any thread; continuations resume on the resolving thread. |
| **Resolver model** | `Resolve<T>`, `Reject`, `promise::Create<T>()` and `MakePromise` cover both `co_return` coroutines and externally driven promises. |
| **Combinators** | `promise::All` collects values into tuples or vectors; `promise::Race` yields the first result as a value, variant or optional. |
| **Async coordination** | `promise::Mutex`, `promise::LockGuard`, `CVPromise` and `StatePromise` for cancellation-aware waits and ready/done workflows. |
| **Threaded dispatch** | `promise::Pool<N>` and single-thread `promise::MessageQueue` return promises for dispatched work. |
| **Lifetime tooling** | `Detach`, `OnAbandon`, `Cancel`, `Watch` and `Watcher` make fire-and-forget and cancellation explicit. |
| **Diagnostics & leak checks** | Opt-in `promise::Logger` diagnostics and `promise::Memcheck()` promise leak tracking in debug builds. |

## Chain, recover, clean up

```cpp
#include <promise/promise.h>

#include <iostream>
#include <stdexcept>

int main() {
   bool cleaned = false;
   auto failing = Promise{[]() -> Promise<int> {
      throw std::runtime_error{"boom"};
      co_return 0;
   }};

   auto recovered = failing
                      .Catch([](std::exception_ptr) { return -1; })
                      .Then([](int value) { return value == -1 ? 42 : value; })
                      .Finally([&cleaned]() { cleaned = true; });
   recovered.WaitDone();

   std::cout << "value: " << recovered.Value() << ", cleaned: " << cleaned << '\n';
}
```

`Catch(std::exception_ptr)` handles any failure; `Catch(const T&)` matches typed exceptions. `Finally` runs on both paths, and throwing from a continuation turns the chain into a rejection you can recover from. Non-promise lambdas are wrapped automatically, while promise-returning lambdas become async links without extra glue.

## Await, compose, coordinate

```cpp
#include <promise/promise.h>
#include <promise/MessageQueue.h>
#include <promise/Mutex.h>
#include <promise/Pool.h>

auto worker = MakePromise([](promise::Pool<4>& pool, promise::MessageQueue& queue) -> Promise<void> {
   auto first  = pool.Dispatch([] { return 20; });
   auto second = pool.Dispatch([] { return 22; });
   auto [a, b] = co_await promise::All(first, second);

   auto ordered = co_await queue.Ensure([value = a + b] { return value; });
   (void)ordered;
   co_return;
});
```

`promise::All` waits for every input and returns a tuple (or a `std::vector<T>` for a container). `promise::Race` resolves with the first winner as a value, `std::variant` or `std::optional`. `promise::Mutex` + `LockGuard` serialize coroutines with cancellation-aware acquisition; `CVPromise` and `StatePromise` cover notification and ready/done transitions. For thread hopping, use `pool.Dispatch(...)` for parallel work and `queue.Ensure(...)` for single-thread affinity; stopping a pool makes later dispatches reject with `QueueStopped`.

```cpp
promise::Mutex mutex;

auto task = MakePromise([&mutex]() -> Promise<void> {
   promise::LockGuard guard{mutex};
   co_await guard.Lock();
   // critical section
   co_return;
});
```

## Resolve later, don't block forever

```cpp
#include <promise/promise.h>

auto [promise, resolve, reject] = Promise<int>::Create();

// Hand resolve/reject to a callback, job or another thread.
(*resolve)(42);

auto value = co_await promise;
```

The same shape works as a resolver-style coroutine - the first parameter being `Resolve<T>` (optionally followed by `Reject`) selects resolver-driven mode automatically:

```cpp
auto coroutine = MakePromise([](Resolve<int> const& resolve, Reject const&) -> Promise<int> {
   resolve(42);
   co_return;
});
```

A directly called coroutine function returns a `Promise<T>` handle too: it starts lazily on first use. Use `MakePromise` when you want the coroutine creation to be explicit, and call `Detach()` for intentional fire-and-forget chains.

## Lifetime and diagnostics

- **RAII ownership.** Handles are reference-counted; dropping the last handle of a pending promise waits for completion unless it was `Detach()`ed. Dropping a never-awaited promise is reported as an error diagnostic.
- **Cancellation-aware promises.** `OnAbandon` runs when the last handle is dropped (`true`) or `Cancel()` requests cancellation (`false`); `Mutex::Lock()` and `CVPromise::Wait(lock)` use the same hook.
- **Observers.** `Watch()` returns a non-owning `Watcher` with `WaitAwaited()`, `WaitDone()` and `Done()` for pools and custom coordination.
- **Introspection.** `Done()`, `Resolved()`, `Rejected()`, `Value()` and `Exception()` read the promise state; `Awaiters()` and `UseCount()` expose subscription counts.
- **Diagnostics.** Declare one `promise::Logger` in `main()` to opt in; `SetLogHandler` redirects `[jsprocpp]` messages. Without a logger, the library is silent.
- **Leak checks.** With `JSPROCPP_MEMCHECK` (debug default ON), hold `promise::Memcheck()` for the process lifetime to report unterminated promise states.

## Coverage and testing

- CI builds and runs the Catch2 test executable on Linux with GCC 14 and Clang 20, and on Windows with MSVC and clang-cl.
- The PR workflow enforces **95 % line** and **85 % branch** coverage floors from `gcovr`; the branch build workflow reports to SonarQube and Codecov.
- AddressSanitizer + UBSan and ThreadSanitizer jobs run the full suite in CI. The suite includes allocation-count checks, `promise::All`/`Race` type matrices, cancellation and diagnostics tests, and explicit-instantiation compile checks.

## Start building

C++23 compiler (GCC 14+, Clang 17+, MSVC 19.36+), CMake 3.20+, Windows or Linux.

```bash
git clone https://github.com/alx-home/JSProCpp.git
cd JSProCpp
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DJSPROCPP_BUILD_TESTS=OFF
cmake --build build --target jsprocpp
```

Or add it to your project with `FetchContent`:

```cmake
include(FetchContent)
FetchContent_Declare(
    jsprocpp
    GIT_REPOSITORY https://github.com/alx-home/JSProCpp.git
    GIT_TAG        master   # pin a commit hash or tag for reproducible builds
)
FetchContent_MakeAvailable(jsprocpp)
target_link_libraries(your_target PRIVATE alx-home::jsprocpp)
```

The build fetches `alx-home::cpp_utils` and the `build_tools` CMake helpers automatically when they are missing. `find_package(jsprocpp CONFIG REQUIRED)` is also supported through Conan (`jsprocpp/1.6.4`) and the `alx-home` vcpkg registry.

## Documentation lives in the wiki

Install options, the complete API tour, the quick card and every edge case - collectives, resolver lifetimes, mutex cancellation, diagnostics, memory checking, cache variables and explicit instantiation - are in the **[JSProCpp wiki](https://github.com/alx-home/JSProCpp/wiki)**.

| Wiki section | What you will find |
| --- | --- |
| [Why this library exists](https://github.com/alx-home/JSProCpp/wiki#why-this-library-exists) | Positioning, feature map and the JS promise mental model |
| [Install instructions](https://github.com/alx-home/JSProCpp/wiki#install-instructions) | Conan, vcpkg, FetchContent and useful cache variables |
| [Quick start](https://github.com/alx-home/JSProCpp/wiki#quick-start) | Build-and-run commands, minimal chains and the quick card |
| [Basic usage](https://github.com/alx-home/JSProCpp/wiki#basic-usage) | Coroutine capture rules, resolver-style promises and combinators |
| [Async synchronization](https://github.com/alx-home/JSProCpp/wiki#promisemutex-and-promiselockguard-for-async-synchronization) | `promise::Mutex`/`LockGuard`, `CVPromise`, `StatePromise`, `promise::Pool` and `MessageQueue` |
| [Type flow and state](https://github.com/alx-home/JSProCpp/wiki#type-flow-after-thencatch) | `Then`/`Catch`/`Finally` typing, introspection, `Detach` and `Watch` |
| [Diagnostics and memory](https://github.com/alx-home/JSProCpp/wiki#diagnostics) | Logger, log levels, `OnAbandon`/`Cancel`, explicit instantiation and `Memcheck` |
| [Build and tests](https://github.com/alx-home/JSProCpp/wiki#build) | CMake targets, examples and the test workflow |

**See it in action:** [`quick_start.cpp`](examples/quick_start.cpp), [`error_handling.cpp`](examples/error_handling.cpp), [`pool_dispatch.cpp`](examples/pool_dispatch.cpp), [`async_primitives.cpp`](examples/async_primitives.cpp) and the [larger example repository](https://github.com/alx-home/JSProCpp_exemples).

## License

MIT - see [LICENSE](LICENSE). Documentation: [wiki](https://github.com/alx-home/JSProCpp/wiki).
