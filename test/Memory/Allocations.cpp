#include "../TestCommon.h"

#include <promise/Mutex.h>

#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <new>

#if defined(_WIN32)
#   include <malloc.h>
#endif

namespace {

thread_local bool        g_track = false;
thread_local std::size_t g_count = 0;
thread_local std::size_t g_bytes = 0;
thread_local std::size_t g_sizes[64]{};
thread_local std::size_t g_num_sizes = 0;

struct Stats {
   std::size_t count{0};
   std::size_t bytes{0};
   std::size_t sizes[64]{};
   std::size_t num_sizes{0};
};

template <class FUN>
Stats
Measure(FUN&& fun) {
   g_count     = 0;
   g_bytes     = 0;
   g_num_sizes = 0;
   g_track     = true;
   fun();
   g_track = false;
   Stats stats{g_count, g_bytes, {}, g_num_sizes};
   for (std::size_t i = 0; i < g_num_sizes; ++i) {
      stats.sizes[i] = g_sizes[i];
   }
   return stats;
}

void
Print(char const* name, Stats const& stats) {
   std::cout << name << ": " << stats.count << " allocations (" << stats.bytes << " bytes) [";
   for (std::size_t i = 0; i < stats.num_sizes; ++i) {
      if (i) {
         std::cout << ", ";
      }
      std::cout << stats.sizes[i];
   }
   std::cout << "]\n";
}

void
RecordSize(std::size_t size) {
   if (g_num_sizes < 64) {
      g_sizes[g_num_sizes++] = size;
   }
}

}  // namespace

void*
operator new(std::size_t size) {
   if (g_track) {
      ++g_count;
      g_bytes += size;
      RecordSize(size);
   }

   if (auto* ptr = std::malloc(size ? size : 1)) {
      return ptr;
   }

   throw std::bad_alloc{};
}

void*
operator new[](std::size_t size) {
   return ::operator new(size);
}

void
operator delete(void* ptr) noexcept {
   std::free(ptr);
}

void
operator delete(void* ptr, std::size_t) noexcept {
   std::free(ptr);
}

void
operator delete[](void* ptr) noexcept {
   std::free(ptr);
}

void
operator delete[](void* ptr, std::size_t) noexcept {
   std::free(ptr);
}

void*
operator new(std::size_t size, std::align_val_t alignment) {
   if (g_track) {
      ++g_count;
      g_bytes += size;
   }

#if defined(_WIN32)
   if (auto* ptr = _aligned_malloc(size ? size : 1, static_cast<std::size_t>(alignment))) {
      return ptr;
   }
#else
   void*      ptr   = nullptr;
   auto const align = static_cast<std::size_t>(alignment);
   if (posix_memalign(&ptr, align < sizeof(void*) ? sizeof(void*) : align, size ? size : 1) == 0) {
      return ptr;
   }
#endif

   throw std::bad_alloc{};
}

void*
operator new[](std::size_t size, std::align_val_t alignment) {
   return ::operator new(size, alignment);
}

void
operator delete(void* ptr, std::align_val_t) noexcept {
#if defined(_WIN32)
   _aligned_free(ptr);
#else
   std::free(ptr);
#endif
}

void
operator delete(void* ptr, std::size_t, std::align_val_t alignment) noexcept {
   ::operator delete(ptr, alignment);
}

void
operator delete[](void* ptr, std::align_val_t alignment) noexcept {
   ::operator delete(ptr, alignment);
}

void
operator delete[](void* ptr, std::size_t, std::align_val_t alignment) noexcept {
   ::operator delete(ptr, alignment);
}

namespace {

struct Metrics {
   Stats create_void{};
   Stats resolve_void{};
   Stats make_promise_void{};
   Stats make_promise_value{};
   Stats then_pending{};
   Stats then_done{};
   Stats catch_pending{};
   Stats pool_dispatch{};
   Stats mutex_lock_uncontended{};
   Stats mutex_lock_contended{};
   Stats cv_notify_empty{};
   Stats cv_notify_waiter{};
   Stats state_promise_ctor{};
   Stats state_promise_reset{};
};

}  // namespace

TEST_CASE("Allocation benchmark", "[Benchmark][Allocations]") {
   Metrics metrics{};

   {
      auto [promise, resolve, reject] = Promise<void>::Create();
      (void)promise;
      (void)reject;
      metrics.resolve_void = Measure([&] {
         (*resolve)();
      });
   }

   {
      std::optional<Promise<void>>   created{};
      std::shared_ptr<Resolve<void>> resolve{};
      metrics.create_void = Measure([&] {
         auto tuple = Promise<void>::Create();
         created.emplace(std::get<0>(tuple));
         resolve = std::get<1>(tuple);
      });
      (*resolve)();
   }

   metrics.make_promise_void = Measure([&] {
      auto promise = MakePromise([]() -> Promise<void> {
         co_return;
      });
      (void)promise;
   });

   metrics.make_promise_value = Measure([&] {
      auto promise = MakePromise([]() -> Promise<int> {
         co_return 42;
      });
      (void)promise;
   });

   {
      auto [promise, resolve, reject] = promise::Create<int>();
      (void)reject;
      metrics.then_pending = Measure([&] {
         auto chained = promise.Then([](int value) {
            return value + 1;
         });
         (*resolve)(1);
         chained.WaitDone();
      });
      (void)promise;
   }

   {
      auto ready        = Promise<int>::Resolve(42);
      metrics.then_done = Measure([&] {
         auto chained = ready.Then([](int value) {
            return value + 1;
         });
         (void)chained;
      });
   }

   {
      auto [promise, resolve, reject] = promise::Create<int>();
      (void)reject;
      metrics.catch_pending = Measure([&] {
         auto chained = promise.Catch([](std::exception_ptr) {
            return 0;
         });
         (*resolve)(1);
         chained.WaitDone();
      });
      (void)promise;
   }

   {
      ::promise::MessageQueue queue{"alloc_bench"};
      metrics.pool_dispatch = Measure([&] {
         auto dispatched = queue.Dispatch([] {
            return 1;
         });
         auto watcher    = dispatched.Watch();
         std::move(dispatched).Detach();
         watcher.WaitDone();
      });
      queue.Stop();
   }

   {
      promise::Mutex mutex{};
      metrics.mutex_lock_uncontended = Measure([&] {
         auto lock = mutex.Lock();
         lock.WaitDone();
         mutex.UnLock();
      });

      auto held = mutex.Lock();
      held.WaitDone();
      metrics.mutex_lock_contended = Measure([&] {
         auto pending = mutex.Lock();
         (void)pending;
      });
      mutex.UnLock();
   }

   {
      CVPromise cv{};
      metrics.cv_notify_empty = Measure([&] {
         cv.Notify();
      });

      auto waiter              = cv.Wait();
      metrics.cv_notify_waiter = Measure([&] {
         cv.Notify();
      });
      waiter.WaitDone();
   }

   {
      StatePromise                state{};
      std::optional<StatePromise> copy{};
      metrics.state_promise_ctor = Measure([&] {
         copy.emplace();
      });
      copy.reset();
      state.Ready();
      metrics.state_promise_reset = Measure([&] {
         state.Reset();
      });
   }

   Print("Create/Resolve<void> tuple creation", metrics.create_void);
   Print("Resolver<void>::Resolve", metrics.resolve_void);
   Print("MakePromise coroutine void", metrics.make_promise_void);
   Print("MakePromise coroutine int", metrics.make_promise_value);
   Print("Then (pending)", metrics.then_pending);
   Print("Then (done)", metrics.then_done);
   Print("Catch (pending)", metrics.catch_pending);
   Print("Pool::Dispatch", metrics.pool_dispatch);
   Print("Mutex::Lock (uncontended)", metrics.mutex_lock_uncontended);
   Print("Mutex::Lock (contended)", metrics.mutex_lock_contended);
   Print("CVPromise::Notify (no waiter)", metrics.cv_notify_empty);
   Print("CVPromise::Notify (waiter)", metrics.cv_notify_waiter);
   Print("StatePromise ctor", metrics.state_promise_ctor);
   Print("StatePromise::Reset", metrics.state_promise_reset);
}
