#include "../TestCommon.h"

#include <promise/core/MessageQueueProxy.inl>

namespace {

struct ObjectOk : promise::MessageQueue {
   using promise::MessageQueue::MessageQueue;

   int value_{0};
};

struct ObjectStopped : promise::MessageQueue {
   explicit ObjectStopped(std::string_view name)
      : promise::MessageQueue(name) {
      Stop();
   }

   int value_{0};
};

}  // namespace

TEST_CASE("MessageQueue dispatch runs work and resolves on queue thread", "[MessageQueue]") {
   promise::MessageQueue queue{"promise-test"};
   std::atomic<bool>     ran_on_queue_thread{false};

   // Catch2 assertions are not thread-safe: the coroutine resumes on the queue thread, so record
   // the observations and assert from the test thread once the flow has completed.
   std::atomic<bool> dispatched_done{false};
   std::atomic<bool> dispatched_resolved{false};
   std::atomic<int>  awaited_value{0};
   std::atomic<int>  stored_value{0};

   auto flow = WPromise{[&]() -> Promise<void> {
      auto dispatched = queue.Dispatch([&queue, &ran_on_queue_thread]() {
         ran_on_queue_thread.store(std::this_thread::get_id() == queue.ThreadId());
         return 42;
      });

      awaited_value.store(co_await dispatched);
      dispatched_done.store(dispatched.Done());
      dispatched_resolved.store(dispatched.Resolved());
      stored_value.store(dispatched.Value());

      co_return;
   }};

   flow.WaitDone();
   REQUIRE(flow.Resolved());
   REQUIRE(dispatched_done.load());
   REQUIRE(dispatched_resolved.load());
   REQUIRE(awaited_value.load() == 42);
   REQUIRE(stored_value.load() == 42);
   REQUIRE(ran_on_queue_thread.load());
   queue.Stop();
}

TEST_CASE("Ensure co_await verifies thread ID consistency in MessageQueue", "[MessageQueue]") {
   promise::MessageQueue queue{"promise-queue-ensure"};

   // Catch2 assertions are not thread-safe: the coroutine resumes on the queue thread, so record
   // the observation and assert from the test thread.
   std::atomic<bool> on_queue_thread{false};

   WPromise promise{[&]() -> Promise<void> {
      co_await queue.Ensure();
      on_queue_thread = (std::this_thread::get_id() == queue.ThreadId());
   }};

   promise.WaitDone();
   REQUIRE(promise.Resolved());
   REQUIRE(on_queue_thread.load());
}

TEST_CASE("MessageQueue Ensure forwards callables and rejects after stop", "[MessageQueue]") {
   promise::MessageQueue queue{"promise-queue-forward"};

   std::atomic<bool> forwarded_on_queue_thread{false};

   auto ensure_call = queue.Ensure([&queue, &forwarded_on_queue_thread]() {
      forwarded_on_queue_thread = (std::this_thread::get_id() == queue.ThreadId());
   });

   ensure_call.WaitDone();
   REQUIRE(ensure_call.Resolved());
   REQUIRE(forwarded_on_queue_thread.load());

   queue.Stop();
   auto ensure_after_stop = queue.Ensure([] {});
   REQUIRE(ensure_after_stop.Rejected());
}

TEST_CASE(
  "MessageQueueProxy non-void operator resolves and rejects as expected",
  "[MessageQueue]"
) {
   utils::queue::Proxy<ObjectOk> proxy_ok{"proxy-ok"};

   auto resolved = proxy_ok(std::function<int(ObjectOk&)>{[](ObjectOk& object) {
      object.value_ = 21;
      return object.value_ * 2;
   }});

   resolved.WaitDone();
   REQUIRE(resolved.Resolved());
   REQUIRE(resolved.Value() == 42);

   auto rejected_from_throw = proxy_ok(std::function<int(ObjectOk&)>{[](ObjectOk&) -> int {
      throw TestError("proxy callback failure");
   }});

   rejected_from_throw.WaitDone();
   REQUIRE(rejected_from_throw.Rejected());
   RequireException<TestError>(rejected_from_throw.Exception());

   utils::queue::Proxy<ObjectStopped> proxy_stopped{"proxy-stopped"};
   auto                               rejected_from_dispatch =
     proxy_stopped(std::function<int(ObjectStopped&)>{[](ObjectStopped&) {
        return 1;
     }});

   rejected_from_dispatch.WaitDone();
   REQUIRE(rejected_from_dispatch.Rejected());
}
