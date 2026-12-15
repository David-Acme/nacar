#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <nacar/base/log/level.hxx>
#include <nacar/base/log/log.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/test/capture-sink.hxx>
#include <nacar/test/manual-clock.hxx>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace
{
using nacar::log::Level;
using nacar::log::PlatformSink;
using nacar::log::Record;

struct Emitted
{
  Level level;
  std::string text;
};

constexpr std::array<Level, 5> ALL_LEVELS{Level::trace, Level::debug,
                                          Level::info, Level::warn,
                                          Level::error};
constexpr std::int64_t SAMPLE_EPOCH_MS = 1797262200123;
constexpr std::size_t THREAD_COUNT = 8;
constexpr std::size_t RECORDS_PER_THREAD = 100;

std::mutex& emittedMutex()
{
  static std::mutex mutex;
  return mutex;
}

std::vector<Emitted>& emittedRecords()
{
  static std::vector<Emitted> records;
  return records;
}

void recordEmit(Level level, std::string_view text)
{
  const std::scoped_lock lock{emittedMutex()};
  emittedRecords().push_back(
      Emitted{.level = level, .text = std::string{text}});
}

std::vector<Emitted> takeEmitted()
{
  const std::scoped_lock lock{emittedMutex()};
  auto records = std::move(emittedRecords());
  emittedRecords().clear();
  return records;
}

Record sampleRecord(Level level, std::string message)
{
  return Record{.level = level,
                .at = nacar::instantFromEpochMs(SAMPLE_EPOCH_MS),
                .message = std::move(message)};
}

nacar::test::CaptureSink& idleSink()
{
  static nacar::test::CaptureSink sink;
  return sink;
}

nacar::test::ManualClock& idleClock()
{
  static nacar::test::ManualClock clock{nacar::instantFromEpochMs(0)};
  return clock;
}

class ConfigScope
{
public:
  explicit ConfigScope(const nacar::log::LogConfig& config)
  {
    nacar::log::configure(config);
  }

  ~ConfigScope()
  {
    nacar::log::configure(nacar::log::LogConfig{.sink = idleSink(),
                                                .clock = idleClock(),
                                                .level = Level::info});
  }

  ConfigScope(const ConfigScope&) = delete;
  ConfigScope& operator=(const ConfigScope&) = delete;
  ConfigScope(ConfigScope&&) = delete;
  ConfigScope& operator=(ConfigScope&&) = delete;
};
}

TEST_CASE(
    "PlatformSink passes each record to its emitter with the record's level")
{
  auto sink = PlatformSink{&recordEmit};
  static_cast<void>(takeEmitted());

  sink.write(sampleRecord(Level::warn, "disk almost full"));

  const auto emitted = takeEmitted();
  REQUIRE(emitted.size() == 1);
  CHECK(emitted[0].level == Level::warn);
}

TEST_CASE(
    "PlatformSink hands the emitter exactly the text formatRecord produces")
{
  auto sink = PlatformSink{&recordEmit};
  static_cast<void>(takeEmitted());
  const auto record = sampleRecord(Level::info, "ni\xc3\xb1o \xe2\x9c\x93");

  sink.write(record);

  const auto emitted = takeEmitted();
  REQUIRE(emitted.size() == 1);
  CHECK(emitted[0].text == nacar::log::formatRecord(record));
  CHECK(emitted[0].text ==
        "2026-12-14T15:30:00.123Z info ni\xc3\xb1o \xe2\x9c\x93\n");
}

TEST_CASE(
    "PlatformSink text ends with one line feed and holds no carriage return")
{
  auto sink = PlatformSink{&recordEmit};
  static_cast<void>(takeEmitted());

  sink.write(sampleRecord(Level::warn, "a\rb\nc\td"));

  const auto emitted = takeEmitted();
  REQUIRE(emitted.size() == 1);
  CHECK(emitted[0].text ==
        "2026-12-14T15:30:00.123Z warn a\\x0db\\x0ac\\x09d\n");
}

TEST_CASE("PlatformSink emits one text per record in call order")
{
  auto sink = PlatformSink{&recordEmit};
  static_cast<void>(takeEmitted());

  sink.write(sampleRecord(Level::info, "first"));
  sink.write(sampleRecord(Level::error, "second"));

  const auto emitted = takeEmitted();
  REQUIRE(emitted.size() == 2);
  CHECK(emitted[0].text == "2026-12-14T15:30:00.123Z info first\n");
  CHECK(emitted[1].text == "2026-12-14T15:30:00.123Z error second\n");
}

TEST_CASE("PlatformSink delivers every level to its emitter unchanged")
{
  auto sink = PlatformSink{&recordEmit};
  static_cast<void>(takeEmitted());

  for (const auto level : ALL_LEVELS) {
    sink.write(sampleRecord(level, "level check"));
  }

  const auto emitted = takeEmitted();
  REQUIRE(emitted.size() == ALL_LEVELS.size());
  auto expected = ALL_LEVELS.begin();
  for (const auto& record : emitted) {
    CHECK(record.level == *expected);
    ++expected;
  }
}

TEST_CASE(
    "configure routes logged records through a PlatformSink to its emitter")
{
  auto sink = PlatformSink{&recordEmit};
  static_cast<void>(takeEmitted());
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = sink,
                                                       .clock = clock,
                                                       .level = Level::error}};

  nacar::log::error("routed {}", 7);

  const auto emitted = takeEmitted();
  REQUIRE(emitted.size() == 1);
  CHECK(emitted[0].level == Level::error);
  CHECK(emitted[0].text == "2026-12-14T15:30:00.123Z error routed 7\n");
}

TEST_CASE("eight threads writing through one PlatformSink reach its emitter "
          "once per record")
{
  auto sink = PlatformSink{&recordEmit};
  static_cast<void>(takeEmitted());

  auto workers = std::vector<std::thread>{};
  for (std::size_t worker = 0; worker < THREAD_COUNT; ++worker) {
    workers.emplace_back([&sink] {
      for (std::size_t index = 0; index < RECORDS_PER_THREAD; ++index) {
        sink.write(sampleRecord(Level::info, "concurrent"));
      }
    });
  }
  for (auto& worker : workers) {
    worker.join();
  }

  const auto emitted = takeEmitted();
  CHECK(emitted.size() == THREAD_COUNT * RECORDS_PER_THREAD);
  for (const auto& record : emitted) {
    CHECK(record.text == "2026-12-14T15:30:00.123Z info concurrent\n");
  }
}
