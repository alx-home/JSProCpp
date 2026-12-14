#include "../TestCommon.h"

#include <string>
#include <utility>
#include <vector>

namespace {
/** @brief Captures library diagnostics for the duration of a test. */
class LogCapture {
public:
   using Entry = std::pair<promise::LogLevel, std::string>;

   LogCapture() {
      promise::SetLogHandler([this](promise::LogLevel level, std::string_view message) {
         entries.emplace_back(level, std::string{message});
      });
   }

   ~LogCapture() { promise::SetLogHandler({}); }

   LogCapture(LogCapture const&)            = delete;
   LogCapture& operator=(LogCapture const&) = delete;

   std::vector<Entry> entries{};
};
}  // namespace

TEST_CASE("Dropping an un-awaited promise reports an error diagnostic", "[Promise][Diagnostics]") {
   RunWithTimeout(5s, [] {
      LogCapture capture;

      promise::Pool<1> pool{"diagnostic-dispatch"};
      {
         auto dropped = pool.Dispatch([] {
            return 0;
         });
         (void)dropped;
      }

      pool.Stop();

      REQUIRE_FALSE(capture.entries.empty());
      REQUIRE(capture.entries.front().first == promise::LogLevel::ERR);
      REQUIRE(capture.entries.front().second.find("never been awaited") != std::string::npos);
   });
}

TEST_CASE("Detached chains do not report a diagnostic", "[Promise][Diagnostics]") {
   RunWithTimeout(5s, [] {
      LogCapture capture;

      auto [promise, resolve, reject] = promise::Create<int>();
      (void)reject;

      std::move(promise).Detach();
      REQUIRE((*resolve)(1));

      REQUIRE(capture.entries.empty());
   });
}

TEST_CASE("Info diagnostics reach the handler and are never fatal", "[Promise][Diagnostics]") {
   RunWithTimeout(5s, [] {
      LogCapture capture;

      REQUIRE_NOTHROW(promise::Log(promise::LogLevel::INFO, "informational message"));

      REQUIRE(capture.entries.size() == 1);
      REQUIRE(capture.entries.front().first == promise::LogLevel::INFO);
      REQUIRE(capture.entries.front().second == "informational message");
   });
}

TEST_CASE(
  "Restoring the default handler keeps info diagnostics non-fatal",
  "[Promise][Diagnostics]"
) {
   RunWithTimeout(5s, [] {
      promise::SetLogHandler([](promise::LogLevel, std::string_view) {});
      promise::SetLogHandler({});

      // The default sink asserts on error-level messages, so only the info path is checked here.
      REQUIRE_NOTHROW(promise::Log(promise::LogLevel::INFO, "default sink"));
   });
}
