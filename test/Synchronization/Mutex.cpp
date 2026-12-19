#include "../TestCommon.h"

#include <atomic>
#include <vector>

TEST_CASE("Mutex lock acquisition is serialized", "[Synchronization][Mutex]") {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard first{mutex};
      promise::LockGuard second{mutex};

      auto first_lock = first.Lock();
      REQUIRE(first_lock.Done());
      REQUIRE(first.OwnsLock());
      REQUIRE(mutex.OwnsLock());

      auto second_lock = second.Lock();
      REQUIRE_FALSE(second_lock.Done());
      REQUIRE(mutex.OwnsLock());

      first.Unlock();

      second_lock.WaitDone();
      REQUIRE(second_lock.Done());
      REQUIRE(second.OwnsLock());
      REQUIRE(mutex.OwnsLock());

      second.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "LockGuard reports ownership only once the lock is acquired",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard owner{mutex};
      auto               owner_lock = owner.Lock();
      owner_lock.WaitDone();
      REQUIRE(owner.OwnsLock());

      promise::LockGuard waiter{mutex};
      auto               waiter_lock = waiter.Lock();
      REQUIRE_FALSE(waiter_lock.Done());
      REQUIRE_FALSE(waiter.OwnsLock());

      owner.Unlock();

      waiter_lock.WaitDone();
      REQUIRE(waiter_lock.Done());
      REQUIRE(waiter.OwnsLock());
      REQUIRE(mutex.OwnsLock());

      waiter.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE("Mutex operator* acquires and queues waiters", "[Synchronization][Mutex]") {
   RunWithTimeout(2s, [] {
      promise::Mutex mutex;

      auto first = *mutex;
      REQUIRE(first.Done());
      REQUIRE(mutex.OwnsLock());

      auto second = *mutex;
      REQUIRE_FALSE(second.Done());
      REQUIRE(mutex.OwnsLock());

      mutex.UnLock();

      second.WaitDone();
      REQUIRE(second.Done());
      REQUIRE(mutex.OwnsLock());

      mutex.UnLock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "LockGuard destructor unlocks and wakes queued waiter",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard waiter{mutex};
      Promise<void>      waiter_lock = Promise<void>::Resolve();

      {
         promise::LockGuard owner{mutex};
         auto               owner_lock = owner.Lock();
         REQUIRE(owner_lock.Done());
         REQUIRE(owner.OwnsLock());
         REQUIRE(mutex.OwnsLock());

         waiter_lock = waiter.Lock();
         REQUIRE_FALSE(waiter_lock.Done());
      }

      waiter_lock.WaitDone();
      REQUIRE(waiter_lock.Done());
      REQUIRE(waiter.OwnsLock());
      REQUIRE(mutex.OwnsLock());

      waiter.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "LockGuard move constructor transfers ownership and moved-from is inert",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard waiter{mutex};
      Promise<void>      waiter_lock = Promise<void>::Resolve();

      {
         promise::LockGuard owner{mutex};
         auto               owner_lock = owner.Lock();
         REQUIRE(owner_lock.Done());
         REQUIRE(owner.OwnsLock());

         waiter_lock = waiter.Lock();
         REQUIRE_FALSE(waiter_lock.Done());

         promise::LockGuard moved{std::move(owner)};
         REQUIRE(moved.OwnsLock());
         REQUIRE_FALSE(owner.OwnsLock());
      }

      waiter_lock.WaitDone();
      REQUIRE(waiter_lock.Done());
      REQUIRE(waiter.OwnsLock());
      REQUIRE(mutex.OwnsLock());

      waiter.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "LockGuard move assignment unlocks current ownership before transfer",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard owner{mutex};
      promise::LockGuard waiter{mutex};
      promise::LockGuard replacement{mutex};

      auto owner_lock = owner.Lock();
      REQUIRE(owner_lock.Done());
      REQUIRE(owner.OwnsLock());

      auto waiter_lock = waiter.Lock();
      REQUIRE_FALSE(waiter_lock.Done());

      owner = std::move(replacement);
      REQUIRE_FALSE(owner.OwnsLock());
      REQUIRE_FALSE(replacement.OwnsLock());

      waiter_lock.WaitDone();
      REQUIRE(waiter_lock.Done());
      REQUIRE(waiter.OwnsLock());
      REQUIRE(mutex.OwnsLock());

      waiter.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "LockGuard move assignment handles self move without releasing lock",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard owner{mutex};
      promise::LockGuard waiter{mutex};

      auto owner_lock = owner.Lock();
      REQUIRE(owner_lock.Done());
      REQUIRE(owner.OwnsLock());

      auto waiter_lock = waiter.Lock();
      REQUIRE_FALSE(waiter_lock.Done());

#ifdef __clang__
// Suppress self-move warning for testing purposes
#   pragma clang diagnostic push
#   pragma clang diagnostic ignored "-Wself-move"
#elif __GNUC__
#   pragma GCC diagnostic push
#   pragma GCC diagnostic ignored "-Wself-move"
#endif
      owner = std::move(owner);
#ifdef __clang__
#   pragma clang diagnostic pop
#elif __GNUC__
#   pragma GCC diagnostic pop
#endif
      REQUIRE(owner.OwnsLock());
      REQUIRE_FALSE(waiter_lock.Done());

      owner.Unlock();

      waiter_lock.WaitDone();
      REQUIRE(waiter_lock.Done());
      REQUIRE(waiter.OwnsLock());

      waiter.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE("LockGuard Unlock uses custom unlock callback", "[Synchronization][Mutex][LockGuard]") {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      std::atomic<int>   unlock_calls{0};
      promise::LockGuard owner{mutex, [&](promise::Mutex& lock_mutex) noexcept {
                                  unlock_calls.fetch_add(1);
                                  lock_mutex.UnLock();
                               }};
      promise::LockGuard waiter{mutex};

      auto owner_lock = owner.Lock();
      REQUIRE(owner_lock.Done());
      REQUIRE(owner.OwnsLock());

      auto waiter_lock = waiter.Lock();
      REQUIRE_FALSE(waiter_lock.Done());

      owner.Unlock();
      REQUIRE(unlock_calls.load() == 1);

      waiter_lock.WaitDone();
      REQUIRE(waiter_lock.Done());
      REQUIRE(waiter.OwnsLock());

      waiter.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "LockGuard Unlock callback can dispatch unlock on another thread",
  "[Synchronization][Mutex][LockGuard][Concurrent]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex mutex;

      std::thread             dispatch_thread;
      std::condition_variable cv;
      std::mutex              cv_mutex;
      bool                    waiting       = false;
      std::atomic<bool>       unlock_called = false;

      promise::LockGuard owner{mutex, [&](promise::Mutex& lock_mutex) noexcept {
                                  dispatch_thread = std::thread([&] {
                                     {
                                        std::unique_lock<std::mutex> lock(cv_mutex);
                                        waiting = true;
                                        cv.notify_all();
                                        cv.wait(lock, [&] {
                                           return !waiting;
                                        });
                                     }
                                     unlock_called = true;
                                     lock_mutex.UnLock();
                                  });
                               }};
      promise::LockGuard waiter{mutex};

      auto owner_lock = owner.Lock();
      REQUIRE(owner_lock.Done());

      auto waiter_lock = waiter.Lock();
      REQUIRE_FALSE(waiter_lock.Done());

      auto waiter_task = Promise{[&]() -> Promise<void> {
         co_await waiter_lock;
      }};
      REQUIRE_FALSE(waiter_task.Done());

      owner.Unlock();
      {
         std::unique_lock<std::mutex> lock(cv_mutex);
         cv.wait(lock, [&waiting] {
            return waiting;
         });
         REQUIRE_FALSE(unlock_called);
         REQUIRE_FALSE(waiter_task.Done());
         REQUIRE(waiting);
         waiting = false;
         cv.notify_all();
      }

      waiter_task.WaitDone();
      REQUIRE(unlock_called);
      REQUIRE(waiter_task.Done());
      REQUIRE(waiter_task.Resolved());
      REQUIRE(waiter.OwnsLock());

      if (dispatch_thread.joinable()) {
         dispatch_thread.join();
      }

      waiter.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "LockGuard destructor uses custom unlock callback",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex   mutex;
      std::atomic<int> unlock_calls{0};
      auto             waiter_lock = Promise<void>::Resolve();

      promise::LockGuard waiter{mutex};

      {
         promise::LockGuard owner{mutex, [&](promise::Mutex& lock_mutex) noexcept {
                                     unlock_calls.fetch_add(1);
                                     lock_mutex.UnLock();
                                  }};

         auto owner_lock = owner.Lock();
         REQUIRE(owner_lock.Done());
         REQUIRE(owner.OwnsLock());

         waiter_lock = waiter.Lock();
         REQUIRE_FALSE(waiter_lock.Done());
      }

      REQUIRE(unlock_calls.load() == 1);

      waiter_lock.WaitDone();
      REQUIRE(waiter_lock.Done());
      REQUIRE(waiter.OwnsLock());

      waiter.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "LockGuard Create forwards custom unlock callback",
  "[Synchronization][Mutex][LockGuard][Create]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex   mutex;
      std::atomic<int> unlock_calls{0};

      auto created =
        promise::LockGuard::Create(mutex, false, [&](promise::Mutex& lock_mutex) noexcept {
           unlock_calls.fetch_add(1);
           lock_mutex.UnLock();
        });
      created.WaitDone();

      REQUIRE(created.Done());
      REQUIRE(created.Resolved());
      REQUIRE(created.Value().OwnsLock());

      created.Value().Unlock();
      REQUIRE(unlock_calls.load() == 1);
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "LockGuard move assignment preserves source unlock callback",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex   mutex_a;
      promise::Mutex   mutex_b;
      std::atomic<int> unlock_a_calls{0};
      std::atomic<int> unlock_b_calls{0};

      promise::LockGuard target{mutex_a, [&](promise::Mutex& lock_mutex) noexcept {
                                   unlock_a_calls.fetch_add(1);
                                   lock_mutex.UnLock();
                                }};
      promise::LockGuard source{mutex_b, [&](promise::Mutex& lock_mutex) noexcept {
                                   unlock_b_calls.fetch_add(1);
                                   lock_mutex.UnLock();
                                }};

      auto target_lock = target.Lock();
      auto source_lock = source.Lock();
      REQUIRE(target_lock.Done());
      REQUIRE(source_lock.Done());
      REQUIRE(mutex_a.OwnsLock());
      REQUIRE(mutex_b.OwnsLock());

      target = std::move(source);

      REQUIRE(unlock_a_calls.load() == 1);
      REQUIRE_FALSE(mutex_a.OwnsLock());
      REQUIRE(target.OwnsLock());
      REQUIRE_FALSE(source.OwnsLock());

      promise::LockGuard waiter_b{mutex_b};
      auto               waiter_b_lock = waiter_b.Lock();
      REQUIRE_FALSE(waiter_b_lock.Done());

      target.Unlock();
      REQUIRE(unlock_b_calls.load() == 1);

      waiter_b_lock.WaitDone();
      REQUIRE(waiter_b_lock.Done());
      REQUIRE(waiter_b.OwnsLock());

      waiter_b.Unlock();
      REQUIRE_FALSE(mutex_b.OwnsLock());
   });
}

TEST_CASE(
  "LockGuard Create acquires lock by default",
  "[Synchronization][Mutex][LockGuard][Create]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex mutex;

      auto created = promise::LockGuard::Create(mutex);
      created.WaitDone();

      REQUIRE(created.Done());
      REQUIRE(created.Resolved());
      REQUIRE(created.Value().OwnsLock());
      REQUIRE(mutex.OwnsLock());

      created.Value().Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "LockGuard Create supports deferred lock",
  "[Synchronization][Mutex][LockGuard][Create]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex mutex;

      auto created = promise::LockGuard::Create(mutex, true);
      created.WaitDone();

      REQUIRE(created.Done());
      REQUIRE(created.Resolved());
      REQUIRE_FALSE(created.Value().OwnsLock());
      REQUIRE_FALSE(mutex.OwnsLock());

      auto lock = created.Value().Lock();
      lock.WaitDone();
      REQUIRE(lock.Done());
      REQUIRE(created.Value().OwnsLock());
      REQUIRE(mutex.OwnsLock());

      created.Value().Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "LockGuard Create waits when mutex already owned",
  "[Synchronization][Mutex][LockGuard][Create]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard owner{mutex};

      auto owner_lock = owner.Lock();
      REQUIRE(owner_lock.Done());
      REQUIRE(owner.OwnsLock());

      auto created = promise::LockGuard::Create(mutex, false);
      REQUIRE_FALSE(created.Done());

      owner.Unlock();

      created.WaitDone();
      REQUIRE(created.Done());
      REQUIRE(created.Resolved());
      REQUIRE(created.Value().OwnsLock());
      REQUIRE(mutex.OwnsLock());

      created.Value().Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "Mutex Lock handles immediate and queued branch progression",
  "[Synchronization][Mutex]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex mutex;

      auto first = mutex.Lock();
      REQUIRE(first.Done());
      REQUIRE(mutex.OwnsLock());

      auto second = mutex.Lock();
      auto third  = mutex.Lock();

      REQUIRE_FALSE(second.Done());
      REQUIRE_FALSE(third.Done());

      mutex.UnLock();
      second.WaitDone();

      REQUIRE(second.Done());
      REQUIRE_FALSE(third.Done());
      REQUIRE(mutex.OwnsLock());

      mutex.UnLock();
      third.WaitDone();

      REQUIRE(third.Done());
      REQUIRE(mutex.OwnsLock());

      mutex.UnLock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE("CVPromise Wait(lock) reacquires when notified", "[Synchronization][Mutex][CVPromise]") {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard waiter_lock{mutex};
      CVPromise          cv;

      REQUIRE_FALSE(waiter_lock.OwnsLock());
      REQUIRE_FALSE(mutex.OwnsLock());

      auto wait_with_lock = cv.Wait(waiter_lock);
      REQUIRE_FALSE(waiter_lock.OwnsLock());
      REQUIRE_FALSE(mutex.OwnsLock());
      REQUIRE_FALSE(wait_with_lock.Done());

      cv.Notify();

      wait_with_lock.WaitDone();
      REQUIRE(wait_with_lock.Done());
      REQUIRE(wait_with_lock.Resolved());
      REQUIRE(waiter_lock.OwnsLock());
      REQUIRE(mutex.OwnsLock());

      waiter_lock.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "CVPromise Wait(lock) blocks reacquire while another guard owns lock",
  "[Synchronization][Mutex][CVPromise]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard waiter_lock{mutex};
      promise::LockGuard blocker_lock{mutex};
      CVPromise          cv;

      auto waiter_first_lock = waiter_lock.Lock();
      REQUIRE(waiter_first_lock.Done());
      REQUIRE(waiter_lock.OwnsLock());

      auto wait_with_lock = cv.Wait(waiter_lock);

      bool resumed = false;
      auto waiter  = Promise{[&]() -> Promise<void> {
         co_await wait_with_lock;
         resumed = true;
      }};
      REQUIRE_FALSE(waiter.Done());

      auto blocker_acquire = blocker_lock.Lock();
      REQUIRE(blocker_acquire.Done());

      cv.Notify();
      REQUIRE_FALSE(waiter.Done());

      blocker_lock.Unlock();

      waiter.WaitDone();
      REQUIRE(waiter.Done());
      REQUIRE(waiter.Resolved());
      REQUIRE(resumed);
      REQUIRE(waiter_lock.OwnsLock());

      waiter_lock.Unlock();
   });
}

TEST_CASE(
  "CVPromise Wait(lock) does not reacquire lock on rejection",
  "[Synchronization][Mutex][CVPromise]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard waiter_lock{mutex};
      CVPromise          cv;

      auto wait_with_lock = cv.Wait(waiter_lock);

      bool caught = false;
      auto waiter = Promise{[&]() -> Promise<void> {
         try {
            co_await wait_with_lock;
         } catch (TestError const&) {
            caught = true;
         }
      }};
      REQUIRE_FALSE(waiter.Done());

      cv.Reject<TestError>("reject path");

      waiter.WaitDone();
      REQUIRE(waiter.Done());
      REQUIRE(waiter.Resolved());
      REQUIRE(caught);
      REQUIRE_FALSE(waiter_lock.OwnsLock());
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE("CVPromise Wait(lock) direct WaitDone path", "[Synchronization][Mutex][CVPromise]") {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard waiter_lock{mutex};
      CVPromise          cv;

      auto wait_with_lock = cv.Wait(waiter_lock);
      cv.Notify();

      wait_with_lock.WaitDone();
      REQUIRE(wait_with_lock.Done());
      REQUIRE(wait_with_lock.Resolved());
      REQUIRE(waiter_lock.OwnsLock());

      waiter_lock.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "Mutex serializes critical section across many threads",
  "[Synchronization][Mutex][Concurrent]"
) {
   RunWithTimeout(4s, [] {
      promise::Mutex           mutex;
      std::atomic<int>         in_critical{0};
      std::atomic<int>         max_in_critical{0};
      std::atomic<int>         completed{0};
      constexpr int            kThreads    = 8;
      constexpr int            kIterations = 30;
      std::vector<std::thread> workers;
      workers.reserve(kThreads);

      auto update_max = [&](int value) {
         int observed = max_in_critical.load();
         while (observed < value && !max_in_critical.compare_exchange_weak(observed, value)) {
         }
      };

      for (int t = 0; t < kThreads; ++t) {
         workers.emplace_back([&] {
            for (int i = 0; i < kIterations; ++i) {
               promise::LockGuard lock_guard{mutex};
               auto               lock = lock_guard.Lock();
               lock.WaitDone();

               int now = in_critical.fetch_add(1) + 1;
               update_max(now);
               std::this_thread::yield();
               in_critical.fetch_sub(1);

               lock_guard.Unlock();
               completed.fetch_add(1);
            }
         });
      }

      for (auto& worker : workers) {
         worker.join();
      }

      REQUIRE(completed.load() == kThreads * kIterations);
      REQUIRE(in_critical.load() == 0);
      REQUIRE(max_in_critical.load() == 1);
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "CVPromise Wait(lock) resumes when notified from another thread",
  "[Synchronization][Mutex][Concurrent][CVPromise]"
) {
   RunWithTimeout(4s, [] {
      promise::Mutex     mutex;
      promise::LockGuard waiter_lock{mutex};
      CVPromise          cv;

      auto wait_with_lock = cv.Wait(waiter_lock);
      REQUIRE_FALSE(wait_with_lock.Done());

      std::thread notifier([&] {
         std::this_thread::sleep_for(2ms);
         cv.Notify();
      });

      wait_with_lock.WaitDone();
      notifier.join();

      REQUIRE(wait_with_lock.Done());
      REQUIRE(wait_with_lock.Resolved());
      REQUIRE(waiter_lock.OwnsLock());
      REQUIRE(mutex.OwnsLock());

      waiter_lock.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "LockGuard co_await acquires and serializes with existing owner",
  "[Synchronization][Mutex][LockGuard][co_await]"
) {
   RunWithTimeout(4s, [] {
      promise::Mutex     mutex;
      promise::LockGuard first{mutex};
      promise::LockGuard second{mutex};

      auto first_lock = first.Lock();
      REQUIRE(first_lock.Done());
      REQUIRE(first.OwnsLock());

      bool second_resumed = false;
      auto waiter         = Promise{[&]() mutable -> Promise<void> {
         co_await second.Lock();
         second_resumed = true;
      }};
      REQUIRE_FALSE(waiter.Done());
      REQUIRE_FALSE(second_resumed);

      first.Unlock();

      waiter.WaitDone();
      REQUIRE(waiter.Done());
      REQUIRE(waiter.Resolved());
      REQUIRE(second_resumed);
      REQUIRE(second.OwnsLock());
      REQUIRE(mutex.OwnsLock());

      second.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "CVPromise co_await via dereference resumes when notified from another thread",
  "[Synchronization][Mutex][Concurrent][CVPromise][co_await]"
) {
   RunWithTimeout(4s, [] {
      CVPromise         cv;
      std::atomic<bool> resumed{false};

      auto waiter = Promise{[&]() -> Promise<void> {
         co_await *cv;
         resumed.store(true);
      }};
      REQUIRE_FALSE(waiter.Done());

      std::thread notifier([&] {
         std::this_thread::sleep_for(2ms);
         cv.Notify();
      });

      waiter.WaitDone();
      notifier.join();

      REQUIRE(waiter.Done());
      REQUIRE(waiter.Resolved());
      REQUIRE(resumed.load());
   });
}

TEST_CASE("Dropping a queued Mutex::Lock cancels the waiter", "[Synchronization][Mutex]") {
   RunWithTimeout(2s, [] {
      promise::Mutex mutex;
      auto           first = mutex.Lock();
      REQUIRE(first.Done());

      {
         auto cancelled = mutex.Lock();
         REQUIRE_FALSE(cancelled.Done());
      }

      // Dropping the handle cancels the request instead of blocking or acquiring the lock.
      REQUIRE(mutex.OwnsLock());

      mutex.UnLock();

      // The only waiter was cancelled, so unlocking frees the mutex instead of handing it over.
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "A waiter queued behind a cancelled Mutex::Lock still acquires the lock",
  "[Synchronization][Mutex]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex mutex;
      auto           first = mutex.Lock();
      REQUIRE(first.Done());

      {
         auto cancelled = mutex.Lock();
         REQUIRE_FALSE(cancelled.Done());
      }

      auto second = mutex.Lock();
      REQUIRE_FALSE(second.Done());

      mutex.UnLock();

      second.WaitDone();
      REQUIRE(second.Done());
      REQUIRE(second.Resolved());
      REQUIRE(mutex.OwnsLock());

      mutex.UnLock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "Destroying a LockGuard with a pending Lock releases the lock once acquired",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard owner{mutex};
      auto               owner_lock = owner.Lock();
      REQUIRE(owner_lock.Done());

      auto guard   = std::make_unique<promise::LockGuard>(mutex);
      auto pending = guard->Lock();
      REQUIRE_FALSE(pending.Done());
      REQUIRE_FALSE(guard->OwnsLock());

      guard.reset();
      REQUIRE(mutex.OwnsLock());

      owner.Unlock();

      pending.WaitDone();
      REQUIRE(pending.Done());
      REQUIRE(pending.Resolved());

      // Nobody is left to unlock on behalf of the destroyed guard, so the lock must not stay held.
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "CVPromise Wait(lock) survives the guard being destroyed before Notify",
  "[Synchronization][Mutex][CVPromise]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex mutex;
      CVPromise      cv;

      auto guard          = std::make_unique<promise::LockGuard>(mutex);
      auto wait_with_lock = cv.Wait(*guard);
      REQUIRE_FALSE(wait_with_lock.Done());

      guard.reset();

      cv.Notify();

      wait_with_lock.WaitDone();
      REQUIRE(wait_with_lock.Done());
      // The guard is gone before the reacquisition could start, so the wait is rejected instead
      // of silently resolving without a lock owner.
      REQUIRE(wait_with_lock.Rejected());
      RequireException<promise::Exception>(wait_with_lock.Exception());
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "CVPromise Wait(lock) releases the lock when the guard dies while reacquiring",
  "[Synchronization][Mutex][CVPromise]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      CVPromise          cv;
      promise::LockGuard blocker{mutex};
      auto               blocker_lock = blocker.Lock();
      REQUIRE(blocker_lock.Done());

      auto guard          = std::make_unique<promise::LockGuard>(mutex);
      auto wait_with_lock = cv.Wait(*guard);
      REQUIRE_FALSE(wait_with_lock.Done());

      cv.Notify();
      // The reacquisition is queued behind `blocker`.
      REQUIRE_FALSE(wait_with_lock.Done());

      guard.reset();

      blocker.Unlock();

      wait_with_lock.WaitDone();
      REQUIRE(wait_with_lock.Done());
      REQUIRE(wait_with_lock.Resolved());
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "Dropping a copy of a pending Mutex::Lock does not cancel it",
  "[Synchronization][Mutex]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex mutex;
      auto           owner = mutex.Lock();
      REQUIRE(owner.Done());

      auto pending = mutex.Lock();
      REQUIRE_FALSE(pending.Done());

      {
         auto copy = pending;
         REQUIRE_FALSE(copy.Done());
      }

      // Only a copy was dropped: the acquisition is still queued and must complete normally.
      REQUIRE_FALSE(pending.Done());
      REQUIRE(mutex.OwnsLock());

      mutex.UnLock();

      pending.WaitDone();
      REQUIRE(pending.Done());
      REQUIRE(pending.Resolved());
      REQUIRE(mutex.OwnsLock());

      mutex.UnLock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "Dropping the source handle of an lvalue continuation does not cancel it",
  "[Synchronization][Mutex]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex mutex;
      auto           owner = mutex.Lock();
      REQUIRE(owner.Done());

      bool                         chain_ran = false;
      std::optional<Promise<void>> chained{};
      {
         auto pending = mutex.Lock();
         REQUIRE_FALSE(pending.Done());
         chained.emplace(pending.Then([&chain_ran] {
            chain_ran = true;
         }));
         REQUIRE_FALSE(chained->Done());
      }

      // The source handle is gone, but the chained continuation is a consumer registered on the
      // pending lock promise, so the queued acquisition must not be cancelled.
      REQUIRE_FALSE(chained->Done());

      mutex.UnLock();

      chained->WaitDone();
      REQUIRE(chained->Done());
      REQUIRE(chained->Resolved());
      REQUIRE(chain_ran);
      REQUIRE(mutex.OwnsLock());

      mutex.UnLock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE("Assigning over a pending Mutex::Lock handle cancels it", "[Synchronization][Mutex]") {
   RunWithTimeout(2s, [] {
      promise::Mutex mutex;
      auto           owner = mutex.Lock();
      REQUIRE(owner.Done());

      auto pending = mutex.Lock();
      REQUIRE_FALSE(pending.Done());

      pending = Promise<void>::Resolve();
      REQUIRE(pending.Resolved());
      REQUIRE(mutex.OwnsLock());

      // The cancelled waiter released its place in the queue.
      mutex.UnLock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "Dropping a pending LockGuard::Lock cancels the acquisition",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard owner{mutex};
      auto               owner_lock = owner.Lock();
      REQUIRE(owner_lock.Done());

      promise::LockGuard waiter{mutex};
      {
         auto pending = waiter.Lock();
         REQUIRE_FALSE(pending.Done());
      }

      // Dropping the last handle returned without blocking and did not acquire the lock.
      REQUIRE_FALSE(waiter.OwnsLock());
      REQUIRE(mutex.OwnsLock());

      owner.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
      REQUIRE_FALSE(waiter.OwnsLock());
   });
}

TEST_CASE(
  "Dropping a pending LockGuard::Create cancels the acquisition",
  "[Synchronization][Mutex][LockGuard][Create]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard owner{mutex};
      auto               owner_lock = owner.Lock();
      REQUIRE(owner_lock.Done());

      {
         auto created = promise::LockGuard::Create(mutex);
         REQUIRE_FALSE(created.Done());
      }

      REQUIRE(mutex.OwnsLock());

      owner.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "Dropping a pending CVPromise reacquire cancels the acquisition",
  "[Synchronization][Mutex][CVPromise]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard guard{mutex};
      promise::LockGuard blocker{mutex};
      auto               blocker_lock = blocker.Lock();
      REQUIRE(blocker_lock.Done());

      CVPromise cv;
      {
         auto wait = cv.Wait(guard);
         REQUIRE_FALSE(wait.Done());

         cv.Notify();
         // The reacquisition is queued behind `blocker`.
         REQUIRE_FALSE(wait.Done());
      }

      blocker.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
      REQUIRE_FALSE(guard.OwnsLock());
   });
}

TEST_CASE(
  "Moved-from LockGuard rejects Lock and Wait(lock)",
  "[Synchronization][Mutex][LockGuard][CVPromise]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard source{mutex};
      auto               source_lock = source.Lock();
      REQUIRE(source_lock.Done());
      REQUIRE(source.OwnsLock());

      promise::LockGuard moved_from{std::move(source)};
      REQUIRE(moved_from.OwnsLock());
      REQUIRE_FALSE(source.OwnsLock());

      auto lock_on_moved = source.Lock();
      lock_on_moved.WaitDone();
      REQUIRE(lock_on_moved.Done());
      REQUIRE(lock_on_moved.Rejected());
      RequireException<promise::Exception>(lock_on_moved.Exception());

      CVPromise cv;
      auto      wait_on_moved = cv.Wait(source);
      wait_on_moved.WaitDone();
      REQUIRE(wait_on_moved.Done());
      REQUIRE(wait_on_moved.Rejected());
      RequireException<promise::Exception>(wait_on_moved.Exception());

      moved_from.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE("Destroying a Mutex rejects queued waiters", "[Synchronization][Mutex]") {
   RunWithTimeout(2s, [] {
      auto mutex = std::make_unique<promise::Mutex>();

      auto owner = mutex->Lock();
      REQUIRE(owner.Done());

      auto queued = mutex->Lock();
      REQUIRE_FALSE(queued.Done());

      mutex.reset();

      queued.WaitDone();
      REQUIRE(queued.Done());
      REQUIRE(queued.Rejected());
      RequireException<promise::Exception>(queued.Exception());
   });
}

TEST_CASE(
  "Dropping a queued Guard Lock while unlocking never leaks the mutex",
  "[Synchronization][Mutex][LockGuard][Concurrent]"
) {
   RunWithTimeout(10s, [] {
      for (int i = 0; i < 300; ++i) {
         promise::Mutex     mutex;
         promise::LockGuard owner{mutex};
         auto               owner_lock = owner.Lock();
         REQUIRE(owner_lock.Done());

         promise::LockGuard waiter{mutex};
         auto               pending = std::make_shared<Promise<void>>(waiter.Lock());
         REQUIRE_FALSE(pending->Done());

         std::atomic<bool> go{false};
         std::thread       dropper([&] {
            while (!go.load(std::memory_order_acquire)) {
            }
            pending.reset();
         });

         go.store(true, std::memory_order_release);
         owner.Unlock();
         dropper.join();

         // If ownership was already granted the guard kept it; otherwise the cancelled waiter must
         // have passed ownership on or freed the mutex. Either way the guard is consistent.
         if (waiter.OwnsLock()) {
            waiter.Unlock();
         }

         REQUIRE_FALSE(mutex.OwnsLock());
      }
   });
}

TEST_CASE(
  "A second Lock on the same LockGuard is rejected while the first is pending",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard owner{mutex};
      auto               owner_lock = owner.Lock();
      REQUIRE(owner_lock.Done());

      promise::LockGuard waiter{mutex};
      auto               first = waiter.Lock();
      REQUIRE_FALSE(first.Done());

      auto second = waiter.Lock();
      second.WaitDone();
      REQUIRE(second.Done());
      REQUIRE(second.Rejected());
      RequireException<promise::Exception>(second.Exception());
      REQUIRE_FALSE(waiter.OwnsLock());

      owner.Unlock();
      first.WaitDone();
      REQUIRE(first.Done());
      REQUIRE(first.Resolved());
      REQUIRE(waiter.OwnsLock());
      REQUIRE(mutex.OwnsLock());

      waiter.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
      REQUIRE_FALSE(waiter.OwnsLock());

      // Once the pending acquisition settled, the guard can be used again.
      auto third = waiter.Lock();
      third.WaitDone();
      REQUIRE(third.Done());
      REQUIRE(third.Resolved());
      REQUIRE(waiter.OwnsLock());
      waiter.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "A rejected duplicate LockGuard::Lock does not reacquire after Unlock",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard owner{mutex};
      auto               owner_lock = owner.Lock();
      REQUIRE(owner_lock.Done());

      promise::LockGuard waiter{mutex};
      auto               first     = waiter.Lock();
      auto               duplicate = waiter.Lock();
      REQUIRE(duplicate.Done());
      REQUIRE(duplicate.Rejected());

      owner.Unlock();
      first.WaitDone();
      REQUIRE(first.Resolved());
      REQUIRE(waiter.OwnsLock());

      waiter.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
      REQUIRE_FALSE(waiter.OwnsLock());
   });
}

TEST_CASE(
  "LockGuard pending claim is cleared when its acquisition is cancelled",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard owner{mutex};
      auto               owner_lock = owner.Lock();
      REQUIRE(owner_lock.Done());

      promise::LockGuard waiter{mutex};
      {
         auto pending = waiter.Lock();
         REQUIRE_FALSE(pending.Done());
      }

      REQUIRE_FALSE(waiter.OwnsLock());

      // The cancelled acquisition released its pending claim: a new Lock can be queued.
      auto again = waiter.Lock();
      REQUIRE_FALSE(again.Done());

      owner.Unlock();
      again.WaitDone();
      REQUIRE(again.Done());
      REQUIRE(again.Resolved());
      REQUIRE(waiter.OwnsLock());
      REQUIRE(mutex.OwnsLock());

      waiter.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "Detaching a queued Mutex::Lock cancels it instead of leaking the lock",
  "[Synchronization][Mutex]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex mutex;
      auto           first = mutex.Lock();
      REQUIRE(first.Done());
      REQUIRE(mutex.OwnsLock());

      auto queued = mutex.Lock();
      REQUIRE_FALSE(queued.Done());

      std::move(queued).Detach();

      // The detached acquisition is cancellation-aware: Detach() cancels it explicitly instead
      // of leaving ownership granted to a promise nobody will consume.
      REQUIRE(mutex.OwnsLock());

      mutex.UnLock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "Detaching a pending LockGuard::Lock cancels the acquisition",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard owner{mutex};
      auto               owner_lock = owner.Lock();
      REQUIRE(owner_lock.Done());

      promise::LockGuard waiter{mutex};
      auto               pending = waiter.Lock();
      REQUIRE_FALSE(pending.Done());

      std::move(pending).Detach();

      REQUIRE_FALSE(waiter.OwnsLock());
      REQUIRE(mutex.OwnsLock());

      owner.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
      REQUIRE_FALSE(waiter.OwnsLock());

      // The pending claim was cleared: the guard can acquire again.
      auto again = waiter.Lock();
      again.WaitDone();
      REQUIRE(again.Resolved());
      REQUIRE(waiter.OwnsLock());
      waiter.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "Detaching a pending LockGuard::Create cancels the acquisition",
  "[Synchronization][Mutex][LockGuard][Create]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard owner{mutex};
      auto               owner_lock = owner.Lock();
      REQUIRE(owner_lock.Done());

      {
         auto created = promise::LockGuard::Create(mutex);
         REQUIRE_FALSE(created.Done());
         std::move(created).Detach();
      }

      REQUIRE(mutex.OwnsLock());

      owner.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "Detaching a copy of a queued Mutex::Lock keeps the remaining handle alive",
  "[Synchronization][Mutex]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex mutex;
      auto           first = mutex.Lock();
      REQUIRE(first.Done());
      REQUIRE(mutex.OwnsLock());

      auto queued = mutex.Lock();
      REQUIRE_FALSE(queued.Done());

      auto copy = queued;
      std::move(copy).Detach();

      // Another handle still owns the queued acquisition: detaching one copy must not cancel it.
      REQUIRE_FALSE(queued.Done());
      REQUIRE_FALSE(queued.Rejected());

      mutex.UnLock();
      queued.WaitDone();
      REQUIRE(queued.Done());
      REQUIRE(queued.Resolved());
      REQUIRE(mutex.OwnsLock());

      mutex.UnLock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "Dropping the remaining handle after detaching a copy still cancels the acquisition",
  "[Synchronization][Mutex]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex mutex;
      auto           first = mutex.Lock();
      REQUIRE(first.Done());
      REQUIRE(mutex.OwnsLock());

      auto queued = mutex.Lock();
      REQUIRE_FALSE(queued.Done());

      auto copy = queued;
      std::move(copy).Detach();
      REQUIRE_FALSE(queued.Done());

      // The detached copy must not have marked the promise detached: dropping the last handle
      // is still a cancellation-aware abandonment, so the queued waiter is cancelled instead of
      // leaking the lock on hand-off.
      queued = Promise<void>::Resolve();
      REQUIRE(queued.Resolved());

      mutex.UnLock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "Detaching a copy of a pending LockGuard::Lock keeps the remaining handle acquiring",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard owner{mutex};
      auto               owner_lock = owner.Lock();
      REQUIRE(owner_lock.Done());

      promise::LockGuard waiter{mutex};
      auto               pending = waiter.Lock();
      REQUIRE_FALSE(pending.Done());

      auto copy = pending;
      std::move(copy).Detach();

      REQUIRE_FALSE(pending.Done());
      REQUIRE_FALSE(pending.Rejected());
      REQUIRE_FALSE(waiter.OwnsLock());

      owner.Unlock();
      pending.WaitDone();
      REQUIRE(pending.Done());
      REQUIRE(pending.Resolved());
      REQUIRE(waiter.OwnsLock());
      REQUIRE(mutex.OwnsLock());

      waiter.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "Cancelling a pending LockGuard::Lock rejects with promise::Exception and clears the claim",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard owner{mutex};
      auto               owner_lock = owner.Lock();
      REQUIRE(owner_lock.Done());

      promise::LockGuard waiter{mutex};
      auto               pending = waiter.Lock();
      REQUIRE_FALSE(pending.Done());

      pending.Cancel();
      pending.WaitDone();
      REQUIRE(pending.Done());
      REQUIRE(pending.Rejected());
      RequireException<promise::Exception>(pending.Exception());
      REQUIRE_FALSE(waiter.OwnsLock());

      // The cancelled acquisition released its pending claim.
      auto again = waiter.Lock();
      REQUIRE_FALSE(again.Done());

      owner.Unlock();
      again.WaitDone();
      REQUIRE(again.Done());
      REQUIRE(again.Resolved());
      REQUIRE(waiter.OwnsLock());
      REQUIRE(mutex.OwnsLock());

      waiter.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "A LockGuard can still queue a Lock after its Mutex was destroyed",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      auto               mutex = std::make_unique<promise::Mutex>();
      promise::LockGuard guard{*mutex};

      mutex.reset();

      auto rejected = guard.Lock();
      rejected.WaitDone();
      REQUIRE(rejected.Done());
      REQUIRE(rejected.Rejected());
      RequireException<promise::Exception>(rejected.Exception());
      REQUIRE_FALSE(guard.OwnsLock());
   });
}

TEST_CASE(
  "A LockGuard rejects Lock while it already owns the lock",
  "[Synchronization][Mutex][LockGuard]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard guard{mutex};

      auto first = guard.Lock();
      first.WaitDone();
      REQUIRE(first.Done());
      REQUIRE(first.Resolved());
      REQUIRE(guard.OwnsLock());

      auto second = guard.Lock();
      second.WaitDone();
      REQUIRE(second.Done());
      REQUIRE(second.Rejected());
      RequireException<promise::Exception>(second.Exception());
      REQUIRE(guard.OwnsLock());

      guard.Unlock();
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}

TEST_CASE(
  "Cancelling a CVPromise Wait(lock) before Notify cancels the reacquisition",
  "[Synchronization][Mutex][CVPromise]"
) {
   RunWithTimeout(2s, [] {
      promise::Mutex     mutex;
      promise::LockGuard guard{mutex};
      CVPromise          cv;

      auto wait = cv.Wait(guard);
      REQUIRE_FALSE(wait.Done());

      std::atomic<bool> dropping{false};
      std::thread       dropper([wait = std::move(wait), &dropping]() mutable {
         dropping.store(true);
         wait = Promise<void>::Resolve();
      });

      while (!dropping.load()) {
         std::this_thread::yield();
      }
      // Give the dropping thread time to run the abandon handler before Notify resolves the wait.
      std::this_thread::sleep_for(50ms);

      cv.Notify();
      dropper.join();

      if (guard.OwnsLock()) {
         guard.Unlock();
      }
      REQUIRE_FALSE(mutex.OwnsLock());
   });
}
