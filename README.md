<p align="center">
    <a style="text-decoration: none; display: inline-block;" href="https://github.com/alx-home/JSProCpp/actions/workflows/build.yml">
        <img alt="Build" src="https://github.com/alx-home/JSProCpp/actions/workflows/build.yml/badge.svg">
    </a>
    <a style="text-decoration: none; display: inline-block;" href="https://sonarqube.alex-home.fr/dashboard?id=alx-home_JSProCpp_e0c87539-310c-4199-b3fc-07405ec32e17">
        <img alt="Quality Gate Status" src="https://sonarqube.alex-home.fr/api/project_badges/measure?project=alx-home_JSProCpp_e0c87539-310c-4199-b3fc-07405ec32e17&metric=alert_status">
    </a>
</p>
<p align="center">
    <a style="text-decoration: none; display: inline-block;" href="https://codecov.io/gh/alx-home/JSProCpp">
        <img alt="codecov" src="https://codecov.io/gh/alx-home/JSProCpp/graph/badge.svg?token=EZ2H8YUFZE">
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
</p>

<p align="center">
	<img src=".github/logo.svg" alt="alx-home promise logo" width="560">
</p>

<h1 align="center">alx-home JSProCpp</h1>

<p align="center">
<strong>JavaScript‑style Promises for modern c++23 — coroutine‑native, fully thread‑safe, and designed for human‑friendly async code.</strong>
</p>

<p align="center">
Chain with <code>Then</code>, recover with <code>Catch</code>, clean up with <code>Finally</code>, and keep captures alive until completion — just like JS promises, but with C++ performance and correctness.
</p>

---

## Why this library exists

c++20 coroutines are powerful, but the ecosystem around them is still low‑level and hard to use.  
JavaScript, on the other hand, nailed the ergonomics of async programming years ago.

This library brings that experience to C++:

- **JS‑style API** (`Then`, `Catch`, `Finally`, chaining, composition)
- **Native coroutine integration** (`co_await`, `Promise<T>` return types)
- **Fully thread‑safe** resolution, rejection, and awaiting
- **Predictable cost model** — one shared state per promise, no hidden thread or timer per link
  (measure with the benchmarks in `test/`)
- **Safe lambda capture lifetime** (captures live until the promise completes)
- **Combinators** like `All`, `Race`, resolver‑style promises, pools, message queues, and async coordination primitives

If you know JavaScript promises, you already know how to use this library — but with the performance and determinism of C++.


## At a glance

| Capability | What you get |
| --- | --- |
| JS‑style ergonomics | `Then`, `Catch`, `Finally`, chaining, composition |
| Native coroutine support | `Promise<T>` return types, seamless `co_await` |
| Full thread safety | Resolve/reject/await from any thread |
| Resolver model | `Resolve<T>`, `Reject`, `Promise<T>` |
| Combinators | `promise::All`, `promise::Race`, `promise::Create<T>()` |
| Async coordination | `promise::Mutex`, `CVPromise`, `StatePromise` |
| Threaded dispatch | `promise::Pool`, `promise::MessageQueue` |
| Introspection | `Done()`, `Resolved()`, `Rejected()`, `Value()`, `Exception()` |

<img width="1100" height="420" alt="image" src="https://github.com/user-attachments/assets/da147329-20f6-4b99-8bb3-074debda3276" />

## Contents

- [Thread safety](#thread-safety)
- [Requirements](#requirements)
- [Quick start](#quick-start)
- [Basic usage](#basic-usage)
- [Quick card](#quick-card)
- [Promise handle types](#promise-handle-types)
- [`MakePromise` scope and coroutine lambda rule](#makepromise-scope-and-coroutine-lambda-rule)
- [Forwarding arguments into `MakePromise`](#forwarding-arguments-into-makepromise)
- [Lambda capture lifetime](#lambda-capture-lifetime)
- [Resolver-style promises](#resolver-style-promises)
- [`Promise::Resolve` and `Promise::Reject`](#promiseresolve-and-promisereject)
- [Using resolvers outside the coroutine scope](#using-resolvers-outside-the-coroutine-scope)
- [`promise::All` and `promise::Race`](#promiseall-and-promiserace)
- [`promise::Mutex` and `promise::LockGuard` for async synchronization](#promisemutex-and-promiselockguard-for-async-synchronization)
- [`CVPromise` for async notification](#cvpromise-for-async-notification)
- [`StatePromise` for ready/done workflows](#statepromise-for-readydone-workflows)
- [`promise::Pool` and `promise::MessageQueue`](#promisepool-and-promisemessagequeue)
- [Finally usage](#finally-usage)
- [Using non-promise lambdas in Then/Catch/Finally](#using-non-promise-lambdas-in-thencatchfinally)
- [Type flow after Then/Catch](#type-flow-after-thencatch)
- [Done, Resolved, Rejected, Value, Exception, Awaiters, UseCount](#done-resolved-rejected-value-exception-awaiters-usecount)
- [`[[nodiscard]]` and detached chains](#nodiscard-and-detached-chains)
- [Detach](#detach)
- [Diagnostics](#diagnostics)
- [Explicit instantiation](#explicit-instantiation)
- [Build](#build)
- [Memory checking](#memory-checking)


## Thread safety

Promise state transitions are internally synchronized.  
You can safely resolve, reject, chain, and `co_await` promises from **any thread** without data races.

> ⚠️ Note: C++ coroutines and `thread_local` do not mix well. A coroutine may resume on a different thread, so `thread_local` state may not be what you expect.

Continuations registered with `Then`/`Catch`/`Finally` and coroutines suspended in `co_await` are
resumed **on the thread that resolves or rejects the promise**, not on the thread that awaited it.
If a continuation must run on a specific thread, hop explicitly (`co_await pool.Dispatch()` or
`co_await queue.Ensure()`).

### Contract violations

Preconditions (resolving twice, reading `Value()` before resolution, using a resolver after its
promise was destroyed) are enforced with `assert`. In `NDEBUG` builds they are undefined behaviour:
validate inputs in your own code if you build with assertions disabled.


## Requirements

- `C++23` compiler (GCC 14+, Clang 17+, MSVC 19.36+).
- `CMake 3.20+`.
- `Conan 2.x` or `vcpkg` (optional, for dependency management).
- `Git` access if CMake needs to fetch **build_tools** or **cpp_utils** automatically.

## Install instructions

Choose one of the following installation methods.

#### Option 1: `Conan`

Use Conan 2 with `CMakeDeps` and `CMakeToolchain`:

```text
[requires]
jsprocpp/1.6.4

[generators]
CMakeDeps
CMakeToolchain
```

Then configure your project with Conan's generated toolchain:

```powershell
conan install . -s build_type=Debug --build=missing
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=build/Debug/generators/conan_toolchain.cmake
cmake --build build
```

Example CMake usage:

```cmake
find_package(jsprocpp CONFIG REQUIRED)

target_link_libraries(your_target PRIVATE alx-home::jsprocpp)
```

#### Option 2: `vcpkg`

You can also install this library with `vcpkg`.

The custom registry used for this package is `github.com/alx-home/vcpkg-registry`.

Then configure your project with vcpkg's toolchain:

```powershell
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=path\to\vcpkg\scripts\buildsystems\vcpkg.cmake
# eg: C:/Program Files/Microsoft Visual Studio/18/Community/VC/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build
```

Example CMake usage:

```cmake
find_package(jsprocpp CONFIG REQUIRED)

target_link_libraries(your_target PRIVATE alx-home::jsprocpp)
```

#### Option 3: CMake (`FetchContent`)

Add `JSProCpp` directly to your CMake project:

- If `win32_library` / `win32_executable` are not available, `JSProCpp` automatically fetches `build_tools`.
- If `alx-home::cpp_utils` is not available, `JSProCpp` automatically fetches that dependency as well.

```cmake
include(FetchContent)

FetchContent_Declare(
	jsprocpp
	GIT_REPOSITORY https://github.com/alx-home/JSProCpp.git
	GIT_TAG 1.6.4
)

FetchContent_MakeAvailable(jsprocpp)

target_link_libraries(your_target PRIVATE alx-home::jsprocpp)
```

### Usage examples

Compiled examples live in [`examples/`](examples) and are built by CI:

- [`quick_start.cpp`](examples/quick_start.cpp) — create, transform, inspect.
- [`error_handling.cpp`](examples/error_handling.cpp) — `Catch`/`Finally`, type flow.
- [`pool_dispatch.cpp`](examples/pool_dispatch.cpp) — thread-pool dispatch and dropped dispatches.
- [`async_primitives.cpp`](examples/async_primitives.cpp) — coroutine-friendly `Mutex`/`LockGuard`.

Build them with `cmake --build build --target jsprocpp_example_quick_start` (or any of the four
target names). A separate, larger example project can be found at
https://github.com/alx-home/JSProCpp_exemples

> ⚠️ Warning: that example repository has not been formally reviewed and was generated with Copilot assistance.

### Useful cache variables

- `JSPROCPP_BUILD_TESTS=OFF` disables the local `JSProCpp_test` executable. This is `OFF` by default when `JSProCpp` is added as a subproject.
- `JSPROCPP_BUILD_EXAMPLES=OFF` disables the `jsprocpp_example_*` targets (same default as `JSPROCPP_BUILD_TESTS`).
- `JSPROCPP_FETCH_BUILD_TOOLS=OFF` means the caller must provide `win32_library` and `win32_executable`.
- `JSPROCPP_BUILD_TOOLS_GIT_REPOSITORY` and `JSPROCPP_BUILD_TOOLS_GIT_TAG` allow pinning or mirroring the helper repository. `JSPROCPP_BUILD_TOOLS_GIT_TAG` is pinned to a commit by default so builds are reproducible.
- `JSPROCPP_FETCH_CPP_UTILS=OFF` means the caller must provide `alx-home::cpp_utils`.
- `JSPROCPP_CPP_UTILS_GIT_REPOSITORY` and `JSPROCPP_CPP_UTILS_GIT_TAG` allow pinning or mirroring the dependency source.
- `JSPROCPP_ENABLE_LEGACY_WPROMISE=ON` re-enables the legacy `WPromise<T>` alias for existing code. It is `OFF` by default; new code should use `Promise<T>`.

## Quick start

Build from this folder:

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target jsprocpp JSProCpp_test
./build/JSProCpp_test.exe
```

Runnable versions of the snippets below live in [`examples/`](examples) and are built by CI, so they
cannot drift from the API.

Minimal async chain:

```cpp
#include <promise/promise.h>

#include <iostream>

int
main() {
   Promise demo{[]() -> Promise<int> { co_return 21; }};

   auto doubled = demo.Then([](int value) { return value * 2; });

   doubled.WaitDone();

   std::cout << "answer: " << doubled.Value() << '\n';  // 42
}
```

## Basic usage

Coroutine bodies are created through `Promise` (or `MakePromise`). Calling a coroutine *function*
directly returns a `Promise<T>` handle: the coroutine starts lazily on first use (`co_await`,
`Done`/`Resolved`/`Rejected`/`Value`/`Exception`/`WaitDone`/`Awaiters`/`UseCount`, `Then`/`Catch`/
`Finally`/`Race`, `Watch`, `Cancel`, `Detach`, `ToPointer`, or destruction of the last handle).
Wrapping the call in `MakePromise` remains the recommended way to make coroutine creation
explicit, but direct calls behave like normal handles.

```cpp
#include <promise/promise.h>

#include <iostream>
#include <stdexcept>

int
main() {
   bool cleaned = false;

   auto failing = Promise{[]() -> Promise<int> {
      throw std::runtime_error{"boom"};
      co_return 0;
   }};

   auto recovered = failing.Catch([](std::exception_ptr) { return -1; })
                      .Then([](int value) { return value == -1 ? 42 : value; })
                      .Finally([&cleaned]() { cleaned = true; });

   recovered.WaitDone();

   std::cout << "value: " << recovered.Value() << ", cleaned: " << cleaned << '\n';  // 42, true
}
```

A fulfilled chain returning a handle instead of a coroutine:

```cpp
Promise FetchCachedOrAsync(bool use_cache) {
   if (use_cache) {
      return Promise<int>::Resolve(42);
   }

   return Promise{[]() -> Promise<int> { co_return 42; }};
}
```

## Quick Card

```cpp
#include <promise/promise.h>
#include <promise/StatePromise.h>
#include <stdexcept>

// -----------------------------------------------------------------------------
// Create a resolver‑enabled promise using Create<T>()
// - 'created' is the Promise<int>
// - 'resolve' is a pointer to the Resolve<int> object
// - 'reject'  is a pointer to the Reject object
// -----------------------------------------------------------------------------
auto [created, resolve, reject] = promise::Create<int>();

(*resolve)(7);  // Resolve the promise with value 7
reject->Apply<std::runtime_error>("Exception argument"); // Safe but ignored (already resolved)

// -----------------------------------------------------------------------------
// Same behavior using MakeRPromise()
// - The lambda defines the resolver‑style coroutine body
// - 'created2' is the resulting Promise<int>
// - 'resolve2' is the Resolve<int> handle
// - 'reject2'  is the Reject handle
// -----------------------------------------------------------------------------
auto [created2, resolve2, reject2] = MakeRPromise(
    [](Resolve<int> const&, Reject const&) -> Promise<int> {
        co_return; // resolver‑style promises always return void
    }
);

reject2->Apply<std::runtime_error>("Exception argument"); // Reject the promise
(*resolve2)(123);  // Safe but ignored (already rejected)

// -----------------------------------------------------------------------------
// Awaiting 'all' produces a std::tuple<int, double, int>
// - The void-producing task is awaited but omitted from the tuple
// - Order is preserved: (created, double, void, int) → (int, double, int)
// -----------------------------------------------------------------------------
auto all = promise::All(
    created,                               // Promise<int>
    [] -> double { return 1.0; },          // Synchronous value
    [] -> Promise<void> { co_return; },    // Coroutine returning void
    [] -> Promise<int> { co_return 2; }    // Coroutine returning int
);
auto [a, b, c] = co_await all;

// -----------------------------------------------------------------------------
// Awaiting 'raced' yields a std::variant<int, double>
// - The result corresponds to whichever task completes first
// - The variant index matches the winning branch:
//       0 → created (int)
//       1 → coroutine returning int
//       2 → synchronous double
// -----------------------------------------------------------------------------
auto raced = promise::Race(
    created,                               // Promise<int>
    [] -> Promise<int> { co_return 1; },   // Coroutine returning int
    [] -> double { return 2.5; }           // Synchronous value
);
auto raced_result = co_await raced;


// -----------------------------------------------------------------------------
// 1. Promise without a resolver
//    - The lambda returns a Promise<int>
//    - No Resolve/Reject handles are provided
//    - The coroutine simply co_returns a value
// -----------------------------------------------------------------------------
Promise prom{[]() -> Promise<int> {	
	co_return 1;
}};

// -----------------------------------------------------------------------------
// 2. Resolver-style promise with explicit Resolve + Reject
//    - The lambda receives both Resolve<int> and Reject
//    - You manually resolve/reject the promise using the Resolve/Reject handles
//    - Promise<int>, true means “resolver-enabled promise”
// -----------------------------------------------------------------------------
Promise prom{[](Resolve<int> const&, Reject const& reject) -> Promise<int> {
	MakeReject<std::runtime_error>(reject, "failed");
	co_return; // Always return void
}};

// -----------------------------------------------------------------------------
// 3. Resolver-style promise with only Resolve<T>
//    - Only the Resolve<int> handle is provided
//    - Useful when failure is not expected or handled elsewhere
//    - You manually resolve the promise with a value
// -----------------------------------------------------------------------------
Promise prom{[](Resolve<int> const& resolve) -> Promise<int> {
	resolve(123);
	co_return; // Always return void
}};

// -----------------------------------------------------------------------------
// 4. Resolver‑style promise with only Reject
//    - The lambda receives only the Reject handle
//    - Useful when the promise can only fail (no success path)
//    - You manually reject the promise with an error
// -----------------------------------------------------------------------------
Promise prom{
    [](Reject const& reject) -> Promise<int> {
        MakeReject<std::runtime_error>(reject, "failed");
        co_return; // Always return void
    }
};

// Create an already‑resolved Promise<int> with value 5
auto ok = Promise<int>::Resolve(5);

// Create an already‑rejected Promise<int> using a specific exception type
auto err = Promise<int>::Reject<std::runtime_error>("fail");

// Create an already‑rejected Promise<int> using MakeReject helper
// (equivalent to Promise<int>::Reject<T>(...))
auto err2 = MakeReject<Promise<int>, std::runtime_error>("failed fast"); // Same

// -----------------------------------------------------------------------------
// promise::Mutex + promise::LockGuard — coroutine-friendly async mutex
// - LockGuard::Lock() returns Promise<void> that resolves once lock is acquired
// - LockGuard::Unlock() releases ownership
// - CVPromise::Wait(lock) releases lock before wait, then reacquires before resolve
// -----------------------------------------------------------------------------
promise::Mutex mutex;
promise::LockGuard lock{mutex};
co_await lock.Lock();

CVPromise cv;
co_await cv.Wait(lock); // unlocks while waiting, lock is reacquired before resolve

if (lock.OwnsLock()) {
	lock.Unlock();
}

// -----------------------------------------------------------------------------
// CVPromise — coroutine‑friendly condition‑variable style primitive
// - co_await *ready     waits until the notifier signals (Notify)
// - Notify()            resolves all current waiters (one‑shot signal)
// - Destroying or rejecting the notifier throws CVPromise::End in waiters
// -----------------------------------------------------------------------------

CVPromise ready;

// Notify all current waiters (one‑shot)
ready.Notify();

// Wait for Notify()
co_await *ready;  

// -----------------------------------------------------------------------------
// StatePromise — coroutine‑friendly state-transition primitive
// - Ready()      signals the "ready" state (non‑terminal, can be reused after Reset)
// - Done()       signals the "done" state (terminal, unblocks all waiters)
// - Wait()       waits for either Ready or Done
// - WaitReady()  waits specifically for Ready
// - WaitDone()   waits specifically for Done
// - WaitDoneWithReject() waits for Done and rejects with End
// - WaitWithReject() waits for Ready or rejects with End if Done comes first
// - IsDone()     returns true only if the state has reached the Done state
// - Reset()      returns the state to its initial (not ready, not done) form for reuse
// -----------------------------------------------------------------------------
StatePromise state;

state.Ready();               // Signal the Ready state (non-terminal)
state.Done();                // Transition to the Done state (terminal, unblocks all waiters)

co_await state.Wait();           // Waits for Ready or Done
co_await state.WaitReady();      // Waits until Ready is signaled
co_await state.WaitDone();       // Waits until Done is signaled
co_await state.WaitDoneWithReject(); // Waits for Done, rejects with End
co_await state.WaitWithReject();     // Waits for Ready, or rejects with End if Done comes first

[[maybe_unused]] bool done = state.IsDone();  // true only if Done() was signaled

state.Reset();        // Reset to initial state (neither Ready nor Done)

```


## Promise handle types

`Promise<T>` is the single generic promise type. Use it everywhere, both as the coroutine return
type in function signatures and as the owning, awaitable handle you store, pass around, or convert
to type-erased pointers via `ToPointer()`. There is no `WITH_RESOLVER` template argument on the
public type: the wrapper handle never depends on the resolver mode.

```cpp
Promise<int> Coroutine() {                 // resolver-less coroutine
   co_return 42;
}

Promise<int> ResolverCoroutine(Resolve<int> const& resolve) { // resolver-driven coroutine
   resolve(42);
   co_return;
}

Promise<int> Wrapper() {                   // ordinary function returning a promise handle
   return Coroutine();
}
```

When `Promise<T>` is used as a coroutine return type, the promise machinery inspects the function
parameters: a coroutine taking `Resolve<T>` or `Reject` parameters is resolver-driven, every other
coroutine returning `Promise<T>` is resolver-less. Resolver-less and resolver-driven promises are
the same `Promise<T>` type and can be stored together (for example in the same `std::vector`).

`WPromise<T>` is kept only as a legacy alias for `Promise<T>`, disabled by default. Set the
`JSPROCPP_ENABLE_LEGACY_WPROMISE` CMake option to `ON` to re-enable it. `VPromise` is the
type-erased base class.

Important: `Promise<T>` is RAII-owning. Handles are reference-counted: dropping a copy of a pending
promise while another handle or a registered continuation (`Then`/`Catch`/`Finally`/`co_await`)
still refers to it is a normal shared-ownership event. When the **last** handle is gone and the
promise is still pending with no awaiters, the destructor waits for completion. This helps prevent
unfinished async work from being dropped silently, but it also means true fire-and-forget flows
should call `Detach()` explicitly.

Cancellation-aware promises (for example `Mutex::Lock()` or `LockGuard::Lock()`) register an
`OnAbandon` handler. The handler receives `true` when the last handle was dropped while the promise
was pending and `false` when `Promise::Cancel()` requested cancellation explicitly. The handler
is not invoked if the promise completed concurrently with the drop, and `Promise::Cancel()` without
a registered handler is a no-op (it leaves the promise untouched and does not mark it as
cancellation-aware). The handler must ensure the promise completes (typically by rejecting it),
because the dropping destructor waits for completion after the handler returns. Dropping a
cancellation-aware handle is a supported cancellation and does not emit the dropped-promise
diagnostic.

`Detach()` relinquishes the detached handle: it stops counting as an owning handle. A pending
detached promise keeps itself alive until it completes and is exempt from abandonment, so
dropping any remaining copies of the handle afterwards neither cancels nor reports the promise.
The same rule applies to the internal detach used when a handle is consumed by an rvalue chain
(`std::move(p).Then(...)`, `Catch`, `Finally`, `Race`).

If a function returns a promise handle (not a coroutine), simply return `Promise<T>`: wrapper
functions and coroutine functions share the same generic return type. `MakePromise` accepts both
(a factory returning an already constructed handle is returned as-is; an unstarted coroutine object
returned by calling a coroutine function is attached to a resolver and started).

## `MakePromise` scope and coroutine lambda rule

Use `MakePromise(...)` as the boundary that creates and owns async work from callables/lambdas.
In practice, `[]() -> Promise<T> { ... }` coroutine lambdas should not be used standalone outside
`MakePromise(...)` or a `Promise<T>` wrapper.

Exception: inside a coroutine that already returns `Promise<U>`, you can `co_await` a function that
returns a promise. The await flow is handled by promise awaitables and the resulting state is
managed through `Promise` internals.

```cpp
#include <promise/promise.h>

// Allowed form 1: wrap coroutine lambdas with MakePromise.
auto wrapped1 = MakePromise([]() -> Promise<int> { co_return 42; });

// Allowed form 2: wrap coroutine lambdas with Promise.
Promise wrapped2{[]() -> Promise<int> {
	co_return 42;
}};

// Invalid: raw standalone coroutine lambda returning Promise (will not work as expected).
// auto raw = []() -> Promise<int> { co_return 42; };
```


## Forwarding arguments into `MakePromise`

`MakePromise` forwards any extra arguments to the callable you pass in. This makes it easy to
use function pointers or function objects without capturing arguments manually.

```cpp
#include <promise/promise.h>

Promise<int> Add(int a, int b) {
	co_return a + b;
}

auto sum = co_await MakePromise(Add, 2, 3);
```

For resolver-style promises, resolver parameters come first, followed by your forwarded
arguments. You may accept just `Resolve<T>` or both `Resolve<T>` and `Reject`.

```cpp
#include <promise/promise.h>

Promise<int> AddAsync(Resolve<int> const& resolve, Reject const&, int a, int b) {
	resolve(a + b);
	co_return;
}

auto sum = co_await MakePromise(AddAsync, 2, 3);

// Resolve-only form (Reject is optional)
Promise<int> AddAsync2(Resolve<int> const& resolve, int a, int b) {
	resolve(a + b);
	co_return;
}

auto sum2 = co_await MakePromise(AddAsync2, 2, 3);
```

## Lambda capture lifetime

Promises store the lambdas you pass to `MakePromise`, `Then`, `Catch`, and `Finally`. That means
captures are kept alive until the promise resolves or rejects. This avoids the typical coroutine
lifetime issue where a lambda's captured values might be destroyed before the coroutine completes.

Example: safe value capture from a local scope

```cpp
#include <promise/promise.h>


Promise MakeGreeting() {
	std::string name = "Alex";
	return [=]() -> Promise<std::string> {
		co_return "Hello, " + name;
	};
}

auto greeting = co_await MakeGreeting();
```

Example: move-only capture kept alive through the chain

```cpp
#include <memory>
#include <promise/promise.h>

Promise UseResource() {
	auto resource = std::make_unique<int>(7);
	return [res = std::move(resource)]() mutable -> Promise<int> {
		co_return *res + 1;
	};
}

auto value = co_await UseResource();
```

Note: reference captures still require the referenced object to outlive the promise.

## Resolver-style promises

Use `Promise<T>` for resolver-style coroutines: the `Resolve<T>` / `Reject` parameters in the
coroutine signature select the resolver-driven promise type automatically.

```cpp
#include <promise/promise.h>

Promise prom{[](Resolve<int> const& resolve, Reject const&) -> Promise<int> {
	resolve(123);
	co_return;
}};

auto value = co_await prom;
```

Reject convenience helpers:

```cpp
#include <promise/promise.h>
#include <stdexcept>

Promise prom2 {[](Resolve<int> const&, Reject const& reject) -> Promise<int> {
	static constexpr bool REJECT_WITH_EXCEPTION = true;

	if constexpr (REJECT_WITH_EXCEPTION) {
		reject(std::runtime_error("failed"));
	} else {
		reject.Apply<std::runtime_error>("failed");
	}
	co_return;
}};
```

`MakeReject<EXCEPTION>(reject, ...)` is relaxed by default. If the promise is already rejected,
it returns `false` instead of throwing. Use `MakeReject<EXCEPTION, false>(reject, ...)` when you
want double rejects to raise an exception instead.

## `Promise::Resolve` and `Promise::Reject`

Use these static helpers to create an already-resolved or already-rejected promise without
starting a coroutine. This is useful for fast paths or for adapting existing sync results.

```cpp
#include <promise/promise.h>
#include <stdexcept>

auto ok = Promise<int>::Resolve(5);
auto value = co_await ok;

auto err = Promise<int>::Reject(std::make_exception_ptr(std::runtime_error("fail")));
auto err2 = MakeReject<Promise<int>, std::runtime_error>("failed fast");
try {
	(void)co_await err;
   (void)co_await err2;
} catch (std::exception const&) {
	// Handle error
}
```

Using `MakeRPromise` (promise + resolver tuple):

```cpp
#include <promise/promise.h>

auto [prom, resolve, reject] = MakeRPromise(
	[](Resolve<int> const&, Reject const&) -> Promise<int> { co_return; }
);

StartAsyncWork([resolve]() {
	(*resolve)(99);
});

auto value = co_await prom;
```

## Using resolvers outside the coroutine scope

Resolvers can be stored and used later (for example from another thread or callback). The
resolver objects are shared, so keep a `std::shared_ptr` to them. The general rule is that you
may call `resolve`/`reject` only while the underlying promise state is still alive or after it
has already completed. The promise handle itself can go out of scope as long as the underlying
state is kept alive (for example by calling `Detach()` or storing the promise elsewhere).

```cpp
#include <promise/promise.h>

auto [prom, resolve, reject] = promise::Create<int>();

StartAsyncWork([resolve]() {
	(*resolve)(42);
});

auto value = co_await prom;
```

```cpp
#include <promise/promise.h>

std::shared_ptr<Resolve<int>> resolver;
std::shared_ptr<Reject> rejecter;

Promise prom {[
	&resolver,
	&rejecter
](Resolve<int> const& resolve, Reject const& reject) -> Promise<int> {
	resolver = resolve.shared_from_this();
	rejecter = reject.shared_from_this();
	co_return;
}};

// Later, from outside the coroutine body:
[[maybe_unused]] auto ok = (*resolver)(42);
// or: (*rejecter)(std::current_exception());

auto value = co_await prom;
```

If you do not need to await the promise but want it to stay alive until resolved, call
`Detach()` on the promise handle before it goes out of scope.

## `promise::All` and `promise::Race`

Use `promise::All(...)` to await every promise and collect all results in a tuple. Use
`promise::Race(...)` to complete as soon as the first promise resolves or rejects.

`promise::All` also accepts a container of `Promise<T>` values:

- `co_await promise::All(container_of_Promise<T>)` returns `std::vector<T>`.
- `co_await promise::All(container_of_Promise<void>)` returns `void`.

```cpp
#include <promise/promise.h>
#include <variant>
#include <vector>

auto all = promise::All(
	[]() -> Promise<int> { co_return 10; },
	[]() -> Promise<void> { co_return; },
	[]() -> Promise<double> { co_return 2.5; }
);

auto [i, d] = co_await all; // std::tuple<int, double>

auto first = promise::Race(
	[]() -> Promise<int> { co_return 1; },
	[]() -> Promise<double> { co_return 2.5; }
);

auto value = co_await first; // std::variant<int, double>

std::vector<Promise<int>> group{
	[]() -> Promise<int> { co_return 3; },
	[]() -> Promise<int> { co_return 7; },
	[]() -> Promise<int> { co_return 11; }
};

auto grouped = promise::All(std::move(group));
auto values = co_await grouped; // std::vector<int>{3, 7, 11}

std::vector<Promise<void>> notifications{
	[]() -> Promise<void> { co_return; },
	[]() -> Promise<void> { co_return; }
};

co_await promise::All(std::move(notifications));
```

Return-type rules for `All`:

- `co_await promise::All(...)` yields a tuple of each resolved value.
- Promises returning `void` are still awaited, but do not contribute a tuple slot.
- For the container overload, `co_await` yields `std::vector<T>` for non-void promise values.
- For the container overload with `Promise<void>`, `co_await` yields `void`.

Return-type rules for `Race`:

- If all raced promises return the same non-void type, `co_await` yields that type.
- If raced promises return different non-void types, `co_await` yields `std::variant<...>`.
- If any raced promise returns `void`, the result becomes `std::optional<...>` (or `void` if all
  are `void`).
- If the first completed promise rejects, the race rejects and can be handled with `Catch`.

## `promise::Mutex` and `promise::LockGuard` for async synchronization

`promise::Mutex` is a coroutine-friendly synchronization primitive for serializing async access.
`promise::LockGuard` provides scoped ownership and explicit lock/unlock operations.

```cpp
#include <promise/Mutex.h>

promise::Mutex mutex;

Promise task{[&]() -> Promise<void> {
		promise::LockGuard lock{mutex};

		co_await lock.Lock();      // wait until lock is acquired
		// critical section
		lock.Unlock();             // release lock

		co_return;
}};
```

Notes:

- `Lock()` is async and returns `Promise<void>`.
- `OwnsLock()` indicates whether the guard currently owns the lock.
- `LockGuard` destructor releases the lock automatically if still owned.
- Multiple waiters are serialized: only one guard owns the lock at a time.
- A guard can only have one acquisition in flight: calling `Lock()` while the same guard already
  owns the lock, or while a previous `Lock()` on that guard is still queued, returns a rejected
  promise with `promise::Exception` instead of queueing a second acquisition.
- `LockGuard` keeps its ownership state in a shared block referenced by its pending acquisitions,
  so destroying the guard while a `Lock()` is still queued is safe: if the lock is acquired later,
  it is released again immediately instead of staying held by a destroyed guard. The lock itself
  has a shared state as well, so a `LockGuard` may outlive its `Mutex` when no custom unlock
  callback is used; custom callbacks receive a `Mutex&` and therefore require the `Mutex` to
  outlive them.
- Dropping the **last** handle of a pending `Mutex::Lock()`, `LockGuard::Lock()`,
  `LockGuard::Create()` or the reacquisition of `CVPromise::Wait(lock)` cancels any still-queued
  request and rejects the promise with `promise::Exception` instead of blocking until acquisition
  and leaking the lock. The cancelled waiter is removed from the queue and the next waiter in FIFO
  order is granted ownership. Dropping such a handle is a supported cancellation and does not emit
  the dropped-promise diagnostic.
- Copies of a handle share ownership: dropping one copy does not cancel anything and does not
  block; only the last handle is abandoned. Dropping a source that still has registered
  continuations (for example an lvalue `.Then(...)`) also does not cancel it: the continuation is
  a consumer and keeps the promise state alive until it completes.
- Once ownership has been granted, the acquisition is complete and cancelling it has no further
  effect; for `LockGuard` the guard owns the lock, and for a resolved raw `Mutex::Lock()` promise
  the holder is responsible for calling `UnLock()`.
- Destroying a `Mutex` rejects every waiter that is still queued with `promise::Exception`
  ("Mutex destroyed").
- `Promise::Cancel()` lets a wrapper explicitly request cancellation of an inner pending promise
  (used by `LockGuard` and `CVPromise` forwarding). It invokes the `OnAbandon` handler with
  `abandoned == false`; it does nothing if the promise already completed or if no `OnAbandon`
  handler is registered (without a handler the promise is left untouched and a later dropped
  handle is still diagnosed as usual).

## `CVPromise` for async notification

`CVPromise` is a coroutine-friendly condition-variable style helper for async notification.
Include it with `#include <promise/CVPromise.h>` when you want one or more coroutines to wait for a signal.

```cpp
#include <promise/CVPromise.h>

CVPromise ready;

Promise waiter{[&]() -> Promise<void> {
    try {
        co_await *ready; // or co_await ready.Wait();
    } catch (const CVPromise::End&) {
        // The notifier was destroyed, or rejected.
    }
    co_return;
}};

ready.Notify(); // resolves the current waiters
```

`CVPromise` also supports lock-aware waiting with `Wait(promise::LockGuard&)`:

```cpp
#include <promise/CVPromise.h>
#include <promise/Mutex.h>

CVPromise cv;
promise::Mutex mutex;

Promise waiter{[&]() -> Promise<void> {
	promise::LockGuard lock{mutex};
	co_await lock.Lock();

	co_await cv.Wait(lock);
	// At this point, lock is reacquired on successful notify path.

	if (lock.OwnsLock()) {
		lock.Unlock();
	}
	co_return;
}};

cv.Notify();
```

Notes:

- `Wait()` returns a `Promise<void>`; `CVPromise` can also be used directly in `co_await` via `operator*()`.
- `Wait(lock)` releases an owned `LockGuard` before waiting and reacquires it on notify.
- The wait captures the guard's shared ownership state rather than a reference to the guard itself,
  so destroying the `LockGuard` while the wait is pending is safe. If the guard is gone before the
  reacquisition starts, the returned promise is rejected with `promise::Exception`; if the guard
  dies while the reacquisition is still queued, the acquired lock is released again immediately.
- Dropping the last handle of the promise returned by `Wait(lock)` while waiting for the lock
  reacquisition cancels that queued reacquisition.
- Cancellation of `Wait(lock)` only covers the reacquisition phase, after `Notify()`. While the
  returned promise is still waiting for `Notify()`, dropping its last handle blocks in the
  destructor until the `CVPromise` completes (`Notify()`, rejection or destruction), exactly
  like dropping a pending `Wait()` promise.
- `Notify()` resolves all current waiters (one-shot signal).
- Destroying or rejecting a `CVPromise` rejects outstanding waiters with `CVPromise::End`.

## `StatePromise` for ready/done workflows

`StatePromise` is a coroutine-friendly state-transition primitive for coordinating ready/done workflows.
It owns two internal promises to allow explicit signaling and waiting for "ready" and "done" states.

```cpp
#include <promise/StatePromise.h>

StatePromise state;

Promise worker{[&]() -> Promise<void> {
    co_await state.WaitReady(); // Wait for Ready
    // ... do work ...
    co_await state.WaitDone();  // Wait for Done
    co_return;
}};

state.Ready(); // Signal the Ready state (non-terminal)
state.Done();  // Signal the Done state (terminal, unblocks all waiters)

if (state.IsDone()) {
    // ready/done cycle is complete
}

// Wait for Ready or Done (whichever comes first)
co_await state.Wait();

// Wait for Ready, or reject with End if Done comes first
co_await state.WaitWithReject();

// Wait for Done, or reject with End
co_await state.WaitDoneWithReject();

// Reset to initial state (neither Ready nor Done)
state.Reset();
```

Methods:

- `Ready()` signals the ready state (non-terminal).
- `Done()` signals the done state (terminal, unblocks all waiters).
- `WaitReady()` waits until `Ready()` is called.
- `WaitDone()` waits until `Done()` is called.
- `Wait()` resolves when either `Ready()` or `Done()` is called.
- `WaitWithReject()` resolves when `Ready()` is called, or rejects with `End` if `Done()` comes first.
- `WaitDoneWithReject()` waits for `Done()` and rejects with `End`.
- `IsDone()` returns `true` once the done state has been reached.
- `Reset()` returns the state to its initial (not ready, not done) form for reuse.

Destroying a `StatePromise` calls `Done()` so waiting coroutines are unblocked.

Thread safety: waiter registration (`Wait*`, `IsDone`) and transitions (`Ready`, `Done`, `Reset`) are
synchronized by an internal mutex, so they can be called from different threads without data races.
Resolvers are invoked after releasing that mutex, which lets a resumed continuation re-enter the
`StatePromise` (for example calling `Reset()`). `Ready()` and `Done()` are idempotent no-ops when the
state is already ready/done, and `Reset()` retires superseded promises safely if a concurrent
transition is still resolving them. The order in which concurrent transitions take effect is still
up to the caller's synchronization.

## `promise::Pool` and `promise::MessageQueue`

Use `promise::Pool<SIZE>` to dispatch work onto worker threads and get back promise handles.
Use `promise::MessageQueue` when you specifically want a single-thread queue and need to funnel
work back onto that queue thread.

```cpp
#include <promise/MessageQueue.h>

promise::Pool<4> pool{"worker"};
promise::MessageQueue queue{"ui"};

auto background = pool.Dispatch([]() {
	return 42;
});

auto ordered = queue.Ensure([]() {
	// Continue on the queue thread.
});

auto value = co_await background;
co_await ordered;
```

Notes:

- `Dispatch(...)` returns a `Promise<T>` or `Promise<void>` depending on the callable.
- Delayed execution is supported via `Dispatch(duration)` and `Dispatch(func, duration)`.
- The no-argument `Dispatch()` overload resolves only once the returned handle is awaited, which is
  what guarantees the continuation runs on the pool thread. Keep (or await) the returned `Promise`.
  Dropping it is safe: the destructor tells the worker that no awaiter is coming and still waits for
  the queued work to finish.
- `MessageQueue::Ensure(...)` is the helper to use when a continuation must run in the message-queue thread context. In practice, use `co_await queue.Ensure();` to switch execution back into that queue when the current code may be running on a different thread, then continue the coroutine from there.
- User-written utilities can observe a promise without owning a handle through `Promise::Watch()`:
  the returned `Watcher` keeps the promise state alive and provides `WaitAwaited()`, `WaitDone()`
  and `Done()` without counting as an owning handle, so dropping the last real handle still
  abandons/cancels the promise and wakes waits in progress. `Pool` itself is built on this public
  API rather than on privileged access to `Promise`.
- `Ensure(...)` is currently an alias for `Dispatch(...)` on a single worker thread.
- `MessageQueue::ThreadId()` returns the queue thread id.

## Finally usage

Use `Finally` to run cleanup regardless of resolve or reject. The handler does not receive a value
or exception.

```cpp
#include <promise/promise.h>

Promise prom{[]() -> Promise<int> {
	co_return 42;
}};

auto done = prom
	.Then([](int value) -> Promise<int> { co_return value + 1; })
	.Catch([](std::exception_ptr) -> Promise<int> { co_return -1; })
	.Finally([]() -> Promise<void> {
		// Cleanup, logging, or release resources here.
		co_return;
	});

(void)co_await done;
```

## Using non-promise lambdas in Then/Catch/Finally

You can also chain `Then`, `Catch`, and `Finally` with non-promise lambdas.
The return values are wrapped into promises automatically.
This avoids creating a coroutine frame for those steps.

```cpp
#include <promise/promise.h>

Promise done{[]() -> Promise<int> { co_return 5; }}
	.Then([](int value) { return value + 10; })
	.Catch([](std::exception_ptr) { return 0; })
	.Finally([]() {
		// Cleanup work.
	});

(void)co_await done;
```

## Type flow after Then/Catch

The type expected by each `Then` or the value you get from `co_await` depends on what the previous
steps can produce. The chain computes a single promise value type, and that is the type passed into
the next `Then` or returned by `co_await`.

Catch argument rules:

- A `Catch` handler must take exactly one argument: `std::exception_ptr` or `const Exception&`.
- Using a specific exception type by const reference behaves like `try { } catch (const T&) { }`.
- A `Catch(std::exception_ptr)` handler always runs for any thrown exception.
- A `Catch(const T&)` handler runs only when the exception is dynamically castable to `T`.
- Typed `Catch(const T&)` is implemented by rethrowing the stored `std::exception_ptr` and
  catching `const T&`, so it works on standard-conforming compilers and only matches when the
  stored exception is of type `T`.
- For typed `Catch(const T&)` that returns a promise, the exception is copied before the
  continuation runs to avoid dangling references when the continuation is async.

You can also use standard `try { } catch { }` inside a coroutine when awaiting another promise.
Exceptions raised by an awaited promise propagate through `co_await` and can be handled normally.

```cpp
#include <promise/promise.h>

Promise<int> MightFail();

Promise Demo{[]() -> Promise<void> {
	try {
		auto value = co_await MightFail();
		(void)value;
	} catch (const std::exception& ex) {
		(void)ex;
	}
	co_return;
}};
```

Then argument rules:

- The value passed to `Then` shall be taken by const reference when it is a value type
  (for example `const T&`, `const std::optional<T>&`, or `const std::variant<...>&`).
- The same const-reference rule applies to `Catch` when its argument is a typed exception.

Value type rules for a `Catch` block:

- If both the previous value type `T` and the `Catch` return type are `void`, the result is
  `Promise<void>`.
- If `T` is non-void and `Catch` returns `void`, the result is `Promise<std::optional<T>>`.
- If `T` is `void` and `Catch` returns `T2`, the result is `Promise<std::optional<T2>>`.
- If `T` and `T2` are the same type, the result is `Promise<T>`.
- If `T` and `T2` differ, the result is `Promise<std::variant<T, T2>>`.

Example with `std::optional` after `Catch`:

```cpp
#include <promise/promise.h>

Promise chain{[]() -> Promise<int> { co_return 1; }}
	.Catch([](std::exception_ptr) -> Promise<void> { co_return; })
	.Then([](std::optional<int> const& value) -> Promise<int> {
		co_return value.value_or(0);
	});

auto result = co_await chain; // result is int
```

Example with `std::variant` when types differ:

```cpp
#include <promise/promise.h>

Promise chain{[]() -> Promise<int> { co_return 2; }}
	.Then([](int const& value) -> Promise<double> { co_return value * 1.5; })
	.Catch([](std::exception_ptr) -> Promise<int> { co_return 0; })
	.Then([](std::variant<int, double> const& value) -> Promise<void> {
		// Handle both types.
		if (std::holds_alternative<int>(value)) {
			(void)std::get<int>(value);
		} else {
			(void)std::get<double>(value);
		}
		co_return;
	});

(void)co_await chain; // co_await type follows the same rules
```

## Done, Resolved, Rejected, Value, Exception, Awaiters, UseCount

These methods let you inspect a promise state without awaiting it:

- `Done()` returns `true` when the promise is resolved or rejected.
- `Resolved()` returns `true` when the promise completed successfully.
- `Rejected()` returns `true` when the promise completed with an exception.
- `Value()` returns the resolved value (only valid when resolved).
- `Exception()` returns the stored exception (only meaningful when rejected).
- `Awaiters()` returns the number of coroutines currently waiting on the promise.
- `UseCount()` returns the total number of awaiter registrations observed by that promise.

```cpp
#include <promise/promise.h>

Promise prom{[]() -> Promise<int> { co_return 10; }};

if (prom.Done()) {
	if (prom.Resolved()) {
		auto value = prom.Value();
		(void)value;
	} else if (prom.Rejected()) {
		auto exception = prom.Exception();
		(void)exception;
	}
}
```

Warnings:

- Calling `Value()` or `Exception()` before the promise is done is invalid and will assert or
  throw, depending on build/runtime checks.
- `Value()` is only valid for resolved promises; `Exception()` is only meaningful for rejected
  promises. Prefer `co_await` or `Then`/`Catch` for correct flow.

## `[[nodiscard]]` and detached chains

`MakePromise`, `Then`, `Catch`, `Finally`, `MakeRPromise`, and the queue/pool dispatch helpers are
annotated so the compiler warns if you create a promise and immediately discard it.

If you intentionally do not need the returned handle, call `Detach()` explicitly:

```cpp
Promise{[]() -> Promise<void> {
	co_return;
}}.Finally([]() {
	// Cleanup only.
}).Detach();
```

## Detach

`Detach()` transfers ownership and lets a promise run without keeping a handle to it. Use it for
fire-and-forget chains when you do not need to await or inspect the result.

Without `Detach()`, destroying an unfinished `Promise` waits for the promise chain to complete.
Before waiting, the destructor also reports that no handle is left to await the promise, so helpers
that wait for an awaiter (such as the no-argument `Pool::Dispatch`) are unblocked instead of
deadlocking the worker.

```cpp
#include <promise/promise.h>

Promise{[]() -> Promise<void> {
	// Do work asynchronously.
	co_return;
}}.Then([]() -> Promise<void> {
	// Follow-up work.
	co_return;
}).Detach();
```

Warnings:

- Once detached, you cannot `co_await`, `Then`, or inspect the promise state anymore.
- Use `Detach()` only when you are sure errors can be ignored or handled internally.
- `Detach()` relinquishes the detached handle: it stops counting as an owning handle. A pending
  detached promise without an `OnAbandon` handler keeps itself alive until completion and is
  exempt from abandonment, so dropping any remaining copies of the handle afterwards neither
  cancels nor reports it. This also applies to the source handle consumed by an rvalue chain
  (`std::move(p).Then(...)`, `Catch`, `Finally`, `Race`).
- A cancellation-aware promise (one with an `OnAbandon` handler, for example `Mutex::Lock()` or
  `LockGuard::Lock()`) is **not** detached fire-and-forget: `Detach()` cancels it explicitly
  (handler invoked with `abandoned == false`) so it cannot acquire a lock or other resource that
  nobody will release, and waits for its completion. For `CVPromise::Wait(lock)` the cancel only
  reaches the queued reacquisition: detaching while still waiting for `Notify()` blocks until the
  `CVPromise` completes, like dropping its last handle.

## Diagnostics

Diagnostics are **opt-in**. Declare one `promise::Logger` at the top of `main()`:

```cpp
#include <promise/promise.h>

int main() {
	promise::Logger logger;   // enables diagnostics for the rest of the program
	// ...
}
```

Without a logger, `Log()` and `SetLogHandler()` do nothing: no output, no assertion. The library
therefore owns no global object with a destructor — nothing to construct before `main()`, nothing
to leak, and no static-destruction-order hazard when a promise outlives the logger.

Every diagnostic carries a `promise::LogLevel`:

- `LogLevel::INFO` — informational, always non-fatal.
- `LogLevel::ERR` — contract violation or caller bug (dropped promise handle, detected leak, ...).
  The **default sink asserts**, so an error is fatal in debug builds unless you install a handler.

Destroying a pending `Promise` that was never awaited is legal but almost always a dropped handle
or a missing `Detach()`, so it is reported at error level:

```cpp
#include <promise/promise.h>

int main() {
	promise::Logger logger;

	promise::SetLogHandler([](promise::LogLevel level, std::string_view message) {
		my_logger().log(level == promise::LogLevel::ERR ? my_logger().error : my_logger().info,
		                "jsprocpp: {}", message);
	});

	// Emit your own diagnostic through the same sink.
	promise::Log(promise::LogLevel::INFO, "worker started");

	// Restore the default sink (tagged stderr + assert on error).
	promise::SetLogHandler({});
}
```

Notes:

- With the default sink, `[jsprocpp][error] <message>` is written to `std::cerr` and followed by
  `assert(false && ...)`; `[jsprocpp][info]` lines are only printed.
- Install a handler to replace that policy (log-and-continue, throw, report to telemetry, ...).
- Diagnostics never throw and are safe to emit from destructors, even during stack unwinding.
- Diagnostics emitted after the logger is destroyed are dropped, which is what happens to promises
  destroyed during static destruction.
- `Detach()` chains are not reported, and neither are promises that somebody already awaited.
- `SetLogHandler` is thread-safe and may be called while other threads are emitting diagnostics.
- The error level is `ERR` rather than `ERROR` because `<wingdi.h>` (via `<windows.h>`) defines
  `#define ERROR 0`. `test/WindowsMacroSafety.cpp` includes `<windows.h>` before the library
  headers, so a future name that collides with a Windows macro fails the build instead of the API.

## Explicit instantiation

Every promise template is defined in headers. If you would rather instantiate only what you use in
one translation unit, define the opt-out macro before including the umbrella header, include the
definitions you need, and instantiate explicitly:

```cpp
#define JSPROCPP_NO_INSTANTIATION          // legacy spelling: PROMINSE_NO_INSTANTIATION_

#include <promise/promise.h>
#include <promise/details/helpers.inl>
#include <promise/details/Resolver.inl>
#include <promise/details/Resolve.inl>
#include <promise/details/Reject.inl>
#include <promise/details/WPromise.inl>
#include <promise/details/Handle.inl>
#include <promise/details/Promise.inl>

template class promise::details::IPromise<int, false>;
template class promise::details::WPromise<int>;
```

This is covered by `test/ExplicitInstantiationOptOut.cpp`, so the include order above is verified.

## Build

From this folder:

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target jsprocpp JSProCpp_test
```

Run the test binary:

```powershell
./build/JSProCpp_test.exe
```

Build the compiled examples as well:

```powershell
cmake --build build --target jsprocpp_example_quick_start jsprocpp_example_error_handling `
  jsprocpp_example_pool_dispatch jsprocpp_example_async_primitives
```

## Memory checking

Enable promise leak detection via CMake options:

- `JSPROCPP_MEMCHECK_DEBUG` (default ON)
- `JSPROCPP_MEMCHECK_RELEASE` (default OFF)
- `JSPROCPP_MEMCHECK_FULL` (default ON)

These options define the public `JSPROCPP_MEMCHECK` and `JSPROCPP_MEMCHECK_FULL` macros for the
library and its consumers. They change the promise layout, so both sides must be built with the same
value (the `PUBLIC` definition takes care of that for CMake and Conan consumers).

Detection is opt-in as well: hold the guard for the whole program. It owns the tracking registry,
so nothing is allocated and nothing is leaked, and promises created without a guard are not tracked.

```cpp
#include <promise/promise.h>

int main() {
#ifdef JSPROCPP_MEMCHECK
	auto const check = promise::Memcheck();
#endif
	// ...
}
```

When the guard is destroyed, leaked promises are reported through `promise::Log` at error level and
the process asserts.