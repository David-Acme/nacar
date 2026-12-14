#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fmt/base.h>
#include <fmt/format.h>
#include <limits>
#include <memory>
#include <mutex>
#include <nacar/base/log/level.hxx>
#include <nacar/base/log/log-config.hxx>
#include <nacar/base/log/log.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/test/capture-sink.hxx>
#include <nacar/test/manual-clock.hxx>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <unistd.h>
#include <vector>

namespace
{
struct Probe
{
  std::atomic<int>& formats;
};
}

template <>
struct fmt::formatter<Probe>
{
  constexpr auto parse(fmt::format_parse_context& context)
  {
    return context.begin();
  }

  auto format(const Probe& probe, fmt::format_context& context) const
  {
    probe.formats.fetch_add(1);
    return fmt::format_to(context.out(), "probe");
  }
};

namespace
{
using nacar::log::Level;

constexpr std::array<Level, 5> ALL_LEVELS{Level::trace, Level::debug,
                                          Level::info, Level::warn,
                                          Level::error};
constexpr std::int64_t SAMPLE_EPOCH_MS = 1797262200123;
constexpr std::int64_t FIRST_SUPPORTED_MS = -62167219200000;
constexpr std::int64_t LAST_SUPPORTED_MS = 253402300799999;
constexpr std::size_t THREAD_COUNT = 8;
constexpr std::size_t RECORDS_PER_THREAD = 1000;
constexpr std::size_t LINES_PER_THREAD = 5000;
constexpr std::size_t RACE_WORKERS = 4;
constexpr std::size_t RACE_RECORDS = 2000;
constexpr std::size_t SWAP_ROUNDS = 500;
constexpr std::size_t READ_CHUNK = 4096;
constexpr std::size_t READ_ROUNDS = 200;
constexpr std::array<Level, 3> LEVELS_KEEPING_INFO{Level::trace, Level::debug,
                                                   Level::info};

bool compiledIn(Level level)
{
  return level >= nacar::log::MIN_LEVEL;
}

void logWith(Level level, Probe probe)
{
  switch (level) {
    case Level::trace:
      nacar::log::trace("{}", probe);
      break;
    case Level::debug:
      nacar::log::debug("{}", probe);
      break;
    case Level::info:
      nacar::log::info("{}", probe);
      break;
    case Level::warn:
      nacar::log::warn("{}", probe);
      break;
    case Level::error:
      nacar::log::error("{}", probe);
      break;
  }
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

using TempFile = std::unique_ptr<std::FILE, int (*)(std::FILE*)>;

TempFile openTempFile()
{
  auto file = TempFile{std::tmpfile(), std::fclose};
  REQUIRE(file != nullptr);
  return file;
}

class FileSink final : public nacar::log::Sink
{
public:
  explicit FileSink(std::FILE& file) : file_{file} {}

  void write(const nacar::log::Record& record) override
  {
    const auto line = nacar::log::formatRecord(record);
    const std::scoped_lock lock{mutex_};
    static_cast<void>(std::fwrite(line.data(), 1, line.size(), &file_));
  }

private:
  std::FILE& file_;
  std::mutex mutex_;
};

std::string readBack(std::FILE& file)
{
  REQUIRE(std::fflush(&file) == 0);
  REQUIRE(std::fseek(&file, 0, SEEK_SET) == 0);
  auto text = std::string{};
  auto chunk = std::array<char, READ_CHUNK>{};
  auto got = std::fread(chunk.data(), 1, chunk.size(), &file);
  while (got > 0) {
    text.append(chunk.data(), got);
    got = std::fread(chunk.data(), 1, chunk.size(), &file);
  }
  return text;
}

std::vector<std::string> splitLines(std::string_view text)
{
  auto lines = std::vector<std::string>{};
  while (!text.empty()) {
    const auto end = text.find('\n');
    REQUIRE(end != std::string_view::npos);
    lines.emplace_back(text.substr(0, end));
    text.remove_prefix(end + 1);
  }
  return lines;
}
}

TEST_CASE("info records the level, the formatted message and the clock instant")
{
  if (!compiledIn(Level::info)) {
    SKIP("info calls are compiled out by NACAR_LOG_MIN_LEVEL");
  }
  auto sink = nacar::test::CaptureSink{};
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = sink,
                                                       .clock = clock,
                                                       .level = Level::info}};

  nacar::log::info("db opened in {} ms", 12);

  const auto records = sink.records();
  REQUIRE(records.size() == 1U);
  CHECK(records[0].level == Level::info);
  CHECK(records[0].message == "db opened in 12 ms");
  CHECK(records[0].at == nacar::instantFromEpochMs(SAMPLE_EPOCH_MS));
}

TEST_CASE("each level records its own name when it is compiled in")
{
  auto sink = nacar::test::CaptureSink{};
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = sink,
                                                       .clock = clock,
                                                       .level = Level::trace}};

  nacar::log::trace("trace message");
  nacar::log::debug("debug message");
  nacar::log::info("info message");
  nacar::log::warn("warn message");
  nacar::log::error("error message");

  const auto records = sink.records();
  auto index = std::size_t{0};
  for (const auto level : ALL_LEVELS) {
    if (!compiledIn(level)) {
      continue;
    }
    REQUIRE(index < records.size());
    CHECK(records[index].level == level);
    CHECK(records[index].message ==
          std::string{nacar::log::levelName(level)} + " message");
    ++index;
  }
  CHECK(index == records.size());
}

TEST_CASE("records below the runtime level are not captured and not formatted")
{
  auto sink = nacar::test::CaptureSink{};
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = sink,
                                                       .clock = clock,
                                                       .level = Level::warn}};
  auto formats = std::atomic<int>{0};

  nacar::log::trace("hidden {}", Probe{formats});
  nacar::log::debug("hidden {}", Probe{formats});
  nacar::log::info("hidden {}", Probe{formats});
  CHECK(formats.load() == 0);
  CHECK(sink.records().empty());

  nacar::log::error("shown {}", Probe{formats});
  CHECK(formats.load() == 1);
  CHECK(sink.records().size() == 1U);
}

TEST_CASE("a call formats its arguments only when its level is compiled in and "
          "enabled")
{
  for (const auto runtime : ALL_LEVELS) {
    for (const auto level : ALL_LEVELS) {
      auto sink = nacar::test::CaptureSink{};
      const auto clock =
          nacar::test::ManualClock{nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)};
      const auto scope = ConfigScope{nacar::log::LogConfig{.sink = sink,
                                                           .clock = clock,
                                                           .level = runtime}};
      auto formats = std::atomic<int>{0};

      logWith(level, Probe{formats});

      const auto shown = compiledIn(level) && level >= runtime;
      CAPTURE(runtime, level);
      CHECK(formats.load() == (shown ? 1 : 0));
      CHECK(sink.records().size() == (shown ? 1U : 0U));
    }
  }
}

TEST_CASE("a message without arguments is recorded literally")
{
  auto sink = nacar::test::CaptureSink{};
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = sink,
                                                       .clock = clock,
                                                       .level = Level::error}};

  nacar::log::error("ready");
  nacar::log::error("{{}} {}", 1);

  const auto records = sink.records();
  REQUIRE(records.size() == 2U);
  CHECK(records[0].message == "ready");
  CHECK(records[1].message == "{} 1");
}

TEST_CASE("levelName gives the lower case name of every level")
{
  CHECK(nacar::log::levelName(Level::trace) == "trace");
  CHECK(nacar::log::levelName(Level::debug) == "debug");
  CHECK(nacar::log::levelName(Level::info) == "info");
  CHECK(nacar::log::levelName(Level::warn) == "warn");
  CHECK(nacar::log::levelName(Level::error) == "error");
}

TEST_CASE("levelName gives unknown for a value outside the enumeration")
{
  CHECK(nacar::log::levelName(std::bit_cast<Level>(std::uint8_t{5})) ==
        "unknown");
  CHECK(nacar::log::levelName(std::bit_cast<Level>(std::uint8_t{255})) ==
        "unknown");
}

TEST_CASE("configure sends later records to the new sink only")
{
  auto first = nacar::test::CaptureSink{};
  auto second = nacar::test::CaptureSink{};
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = first,
                                                       .clock = clock,
                                                       .level = Level::error}};

  nacar::log::error("before swap");
  nacar::log::configure(nacar::log::LogConfig{.sink = second,
                                              .clock = clock,
                                              .level = Level::error});
  nacar::log::error("after swap");

  const auto firstRecords = first.records();
  const auto secondRecords = second.records();
  REQUIRE(firstRecords.size() == 1U);
  REQUIRE(secondRecords.size() == 1U);
  CHECK(firstRecords[0].message == "before swap");
  CHECK(secondRecords[0].message == "after swap");
}

TEST_CASE("configure applies its level to the next record")
{
  auto sink = nacar::test::CaptureSink{};
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = sink,
                                                       .clock = clock,
                                                       .level = Level::error}};

  nacar::log::warn("dropped by error level");
  nacar::log::error("kept");
  CHECK(sink.records().size() == 1U);

  nacar::log::configure(nacar::log::LogConfig{.sink = sink,
                                              .clock = clock,
                                              .level = Level::trace});
  nacar::log::error("kept again");
  nacar::log::trace("trace");

  const auto records = sink.records();
  CHECK(records.size() == (compiledIn(Level::trace) ? 3U : 2U));
}

TEST_CASE("configure takes the clock for records logged after it")
{
  const auto first = nacar::test::ManualClock{nacar::instantFromEpochMs(1000)};
  const auto second = nacar::test::ManualClock{nacar::instantFromEpochMs(2000)};
  auto sink = nacar::test::CaptureSink{};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = sink,
                                                       .clock = first,
                                                       .level = Level::error}};

  nacar::log::error("first clock");
  nacar::log::configure(nacar::log::LogConfig{.sink = sink,
                                              .clock = second,
                                              .level = Level::error});
  nacar::log::error("second clock");

  const auto records = sink.records();
  REQUIRE(records.size() == 2U);
  CHECK(records[0].at == nacar::instantFromEpochMs(1000));
  CHECK(records[1].at == nacar::instantFromEpochMs(2000));
}

TEST_CASE("detail enabled follows the runtime level")
{
  auto sink = nacar::test::CaptureSink{};
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = sink,
                                                       .clock = clock,
                                                       .level = Level::warn}};

  CHECK_FALSE(nacar::log::detail::enabled(Level::info));
  CHECK(nacar::log::detail::enabled(Level::warn));
  CHECK(nacar::log::detail::enabled(Level::error));
}

TEST_CASE("detail emit drops a record below the runtime level")
{
  auto sink = nacar::test::CaptureSink{};
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = sink,
                                                       .clock = clock,
                                                       .level = Level::error}};

  nacar::log::detail::emit(Level::info, "dropped");
  CHECK(sink.records().empty());

  nacar::log::detail::emit(Level::error, "kept");
  const auto records = sink.records();
  REQUIRE(records.size() == 1U);
  CHECK(records[0].message == "kept");
}

TEST_CASE("formatRecord writes the timestamp, the level and the message on one "
          "line")
{
  const auto record =
      nacar::log::Record{.level = Level::info,
                         .at = nacar::instantFromEpochMs(SAMPLE_EPOCH_MS),
                         .message = "db opened"};

  CHECK(nacar::log::formatRecord(record) ==
        "2026-12-14T15:30:00.123Z info db opened\n");
}

TEST_CASE("formatRecord writes an empty message as the timestamp and the level")
{
  const auto record =
      nacar::log::Record{.level = Level::info,
                         .at = nacar::instantFromEpochMs(SAMPLE_EPOCH_MS),
                         .message = ""};

  CHECK(nacar::log::formatRecord(record) == "2026-12-14T15:30:00.123Z info \n");
}

TEST_CASE("formatRecord writes the first and last supported instants as text")
{
  CHECK(nacar::log::formatRecord(
            nacar::log::Record{.level = Level::warn,
                               .at = nacar::instantFromEpochMs(
                                   FIRST_SUPPORTED_MS),
                               .message = "edge"}) ==
        "0000-01-01T00:00:00.000Z warn edge\n");
  CHECK(
      nacar::log::formatRecord(
          nacar::log::Record{.level = Level::warn,
                             .at = nacar::instantFromEpochMs(LAST_SUPPORTED_MS),
                             .message = "edge"}) ==
      "9999-12-31T23:59:59.999Z warn edge\n");
}

TEST_CASE(
    "formatRecord writes the epoch milliseconds when the instant is out of "
    "range")
{
  CHECK(nacar::log::formatRecord(
            nacar::log::Record{.level = Level::warn,
                               .at = nacar::instantFromEpochMs(
                                   FIRST_SUPPORTED_MS - 1),
                               .message = "clock"}) ==
        "@-62167219200001 warn clock\n");
  CHECK(nacar::log::formatRecord(
            nacar::log::Record{.level = Level::warn,
                               .at = nacar::instantFromEpochMs(
                                   LAST_SUPPORTED_MS + 1),
                               .message = "clock"}) ==
        "@253402300800000 warn clock\n");
  CHECK(nacar::log::formatRecord(
            nacar::log::Record{.level = Level::warn,
                               .at = nacar::instantFromEpochMs(
                                   std::numeric_limits<std::int64_t>::min()),
                               .message = "clock"}) ==
        "@-9223372036854775808 warn clock\n");
  CHECK(nacar::log::formatRecord(
            nacar::log::Record{.level = Level::warn,
                               .at = nacar::instantFromEpochMs(
                                   std::numeric_limits<std::int64_t>::max()),
                               .message = "clock"}) ==
        "@9223372036854775807 warn clock\n");
}

TEST_CASE("formatRecord escapes control characters and backslashes so a record "
          "stays on one line")
{
  const auto message =
      std::string{"a\nb\rc\td"} + "\x01" + "e" + "\x7f" + "f\\g";
  const auto text = nacar::log::formatRecord(
      nacar::log::Record{.level = Level::info,
                         .at = nacar::instantFromEpochMs(SAMPLE_EPOCH_MS),
                         .message = message});

  CHECK(text ==
        "2026-12-14T15:30:00.123Z info a\\x0ab\\x0dc\\x09d\\x01e\\x7ff\\\\g\n");
  CHECK(std::ranges::count(text, '\n') == 1);
}

TEST_CASE("formatRecord escapes 0x1f and keeps 0x20 and 0x7e raw at the edges")
{
  const auto message = std::string{"\x1f"} + " " + "~" + "\x7f" + "x";
  const auto text = nacar::log::formatRecord(
      nacar::log::Record{.level = Level::info,
                         .at = nacar::instantFromEpochMs(SAMPLE_EPOCH_MS),
                         .message = message});

  CHECK(text == "2026-12-14T15:30:00.123Z info \\x1f ~\\x7fx\n");
}

TEST_CASE("formatRecord escapes an embedded NUL byte")
{
  const auto message = std::string{"a\0b", 3};
  const auto text = nacar::log::formatRecord(
      nacar::log::Record{.level = Level::info,
                         .at = nacar::instantFromEpochMs(SAMPLE_EPOCH_MS),
                         .message = message});

  CHECK(text == "2026-12-14T15:30:00.123Z info a\\x00b\n");
}

TEST_CASE("formatRecord keeps UTF-8 text unchanged")
{
  const auto text = nacar::log::formatRecord(
      nacar::log::Record{.level = Level::info,
                         .at = nacar::instantFromEpochMs(SAMPLE_EPOCH_MS),
                         .message = "ni\xc3\xb1o \xe2\x9c\x93"});

  CHECK(text == "2026-12-14T15:30:00.123Z info ni\xc3\xb1o \xe2\x9c\x93\n");
}

TEST_CASE("StderrSink writes a formatted record to stderr")
{
  const auto record =
      nacar::log::Record{.level = Level::error,
                         .at = nacar::instantFromEpochMs(SAMPLE_EPOCH_MS),
                         .message = "stderr sink check"};

  auto fds = std::array<int, 2>{};
  REQUIRE(pipe(fds.data()) == 0);
  static_cast<void>(std::fflush(stderr));
  const auto saved = dup(STDERR_FILENO);
  REQUIRE(saved >= 0);
  const auto redirected = dup2(fds[1], STDERR_FILENO) >= 0;

  auto sink = nacar::log::StderrSink{};
  sink.write(record);
  static_cast<void>(std::fflush(stderr));
  static_cast<void>(dup2(saved, STDERR_FILENO));
  static_cast<void>(close(saved));
  static_cast<void>(close(fds[1]));

  auto text = std::string{};
  auto chunk = std::array<char, READ_CHUNK>{};
  for (auto got = read(fds[0], chunk.data(), chunk.size()); got > 0;
       got = read(fds[0], chunk.data(), chunk.size())) {
    text.append(chunk.data(), static_cast<std::size_t>(got));
  }
  static_cast<void>(close(fds[0]));
  CHECK(redirected);
  CHECK(text == nacar::log::formatRecord(record));
}

TEST_CASE("a stream sink writes each record as one line in call order")
{
  auto file = openTempFile();
  auto sink = FileSink{*file};

  sink.write(
      nacar::log::Record{.level = Level::info,
                         .at = nacar::instantFromEpochMs(SAMPLE_EPOCH_MS),
                         .message = "first"});
  sink.write(
      nacar::log::Record{.level = Level::warn,
                         .at = nacar::instantFromEpochMs(SAMPLE_EPOCH_MS + 1),
                         .message = "second"});

  CHECK(readBack(*file) == "2026-12-14T15:30:00.123Z info first\n"
                           "2026-12-14T15:30:00.124Z warn second\n");
}

TEST_CASE("a record with an instant before year 0000 reaches the stream as its "
          "epoch milliseconds")
{
  auto file = openTempFile();
  auto sink = FileSink{*file};
  const auto clock = nacar::test::ManualClock{
      nacar::instantFromEpochMs(FIRST_SUPPORTED_MS - 1)};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = sink,
                                                       .clock = clock,
                                                       .level = Level::error}};

  nacar::log::error("clock rolled back");

  CHECK(readBack(*file) == "@-62167219200001 error clock rolled back\n");
}

TEST_CASE("a record with an instant after year 9999 reaches the stream as its "
          "epoch milliseconds")
{
  auto file = openTempFile();
  auto sink = FileSink{*file};
  const auto clock = nacar::test::ManualClock{
      nacar::instantFromEpochMs(LAST_SUPPORTED_MS + 1)};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = sink,
                                                       .clock = clock,
                                                       .level = Level::error}};

  nacar::log::error("clock ran ahead");

  CHECK(readBack(*file) == "@253402300800000 error clock ran ahead\n");
}

TEST_CASE("CaptureSink keeps records in call order and clear removes them")
{
  auto sink = nacar::test::CaptureSink{};
  sink.write(
      nacar::log::Record{.level = Level::info,
                         .at = nacar::instantFromEpochMs(SAMPLE_EPOCH_MS),
                         .message = "first"});
  sink.write(
      nacar::log::Record{.level = Level::info,
                         .at = nacar::instantFromEpochMs(SAMPLE_EPOCH_MS),
                         .message = "second"});

  const auto before = sink.records();
  REQUIRE(before.size() == 2U);
  CHECK(before[0].message == "first");
  CHECK(before[1].message == "second");

  sink.clear();
  CHECK(sink.records().empty());
  CHECK(before.size() == 2U);
}

TEST_CASE("CaptureSink accepts writes and reads from threads at the same time")
{
  auto sink = nacar::test::CaptureSink{};
  {
    auto workers = std::vector<std::jthread>{};
    for (auto writer = std::size_t{0}; writer < THREAD_COUNT; ++writer) {
      workers.emplace_back([&sink, writer] {
        for (auto index = std::size_t{0}; index < RECORDS_PER_THREAD; ++index) {
          sink.write(
              nacar::log::Record{.level = Level::error,
                                 .at =
                                     nacar::instantFromEpochMs(SAMPLE_EPOCH_MS),
                                 .message = fmt::format("writer {} record {}",
                                                        writer, index)});
        }
      });
    }
    workers.emplace_back([&sink] {
      for (auto round = std::size_t{0}; round < READ_ROUNDS; ++round) {
        static_cast<void>(sink.records().size());
      }
    });
  }

  const auto records = sink.records();
  REQUIRE(records.size() == THREAD_COUNT * RECORDS_PER_THREAD);
  auto captured = std::set<std::string>{};
  for (const auto& record : records) {
    captured.insert(record.message);
  }
  CHECK(captured.size() == records.size());
}

TEST_CASE("eight threads logging a thousand records each are captured exactly "
          "once")
{
  auto sink = nacar::test::CaptureSink{};
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = sink,
                                                       .clock = clock,
                                                       .level = Level::error}};
  {
    auto workers = std::vector<std::jthread>{};
    for (auto worker = std::size_t{0}; worker < THREAD_COUNT; ++worker) {
      workers.emplace_back([worker] {
        for (auto index = std::size_t{0}; index < RECORDS_PER_THREAD; ++index) {
          nacar::log::error("thread {} record {}", worker, index);
        }
      });
    }
  }

  const auto records = sink.records();
  REQUIRE(records.size() == THREAD_COUNT * RECORDS_PER_THREAD);
  auto captured = std::set<std::string>{};
  for (const auto& record : records) {
    captured.insert(record.message);
  }
  auto expected = std::set<std::string>{};
  for (auto worker = std::size_t{0}; worker < THREAD_COUNT; ++worker) {
    for (auto index = std::size_t{0}; index < RECORDS_PER_THREAD; ++index) {
      expected.insert(fmt::format("thread {} record {}", worker, index));
    }
  }
  CHECK(captured.size() == records.size());
  CHECK(captured == expected);
}

TEST_CASE("eight threads logging five thousand lines each reach a real file "
          "without interleaving")
{
  auto file = openTempFile();
  auto sink = FileSink{*file};
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = sink,
                                                       .clock = clock,
                                                       .level = Level::error}};
  {
    auto workers = std::vector<std::jthread>{};
    for (auto worker = std::size_t{0}; worker < THREAD_COUNT; ++worker) {
      workers.emplace_back([worker] {
        for (auto index = std::size_t{0}; index < LINES_PER_THREAD; ++index) {
          nacar::log::error("worker {} line {}", worker, index);
        }
      });
    }
  }

  const auto text = readBack(*file);
  CHECK(std::ranges::count(text, '\n') ==
        static_cast<std::ptrdiff_t>(THREAD_COUNT * LINES_PER_THREAD));
  const auto lines = splitLines(text);
  auto captured = std::set<std::string>{lines.begin(), lines.end()};
  auto expected = std::set<std::string>{};
  for (auto worker = std::size_t{0}; worker < THREAD_COUNT; ++worker) {
    for (auto index = std::size_t{0}; index < LINES_PER_THREAD; ++index) {
      expected.insert(
          fmt::format("2026-12-14T15:30:00.123Z error worker {} line {}",
                      worker, index));
    }
  }
  CHECK(lines.size() == THREAD_COUNT * LINES_PER_THREAD);
  CHECK(captured.size() == lines.size());
  CHECK(captured == expected);
}

TEST_CASE(
    "configure racing with logging threads delivers each record to exactly "
    "one sink")
{
  auto first = nacar::test::CaptureSink{};
  auto second = nacar::test::CaptureSink{};
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = first,
                                                       .clock = clock,
                                                       .level = Level::error}};
  {
    auto workers = std::vector<std::jthread>{};
    for (auto worker = std::size_t{0}; worker < RACE_WORKERS; ++worker) {
      workers.emplace_back([worker] {
        for (auto index = std::size_t{0}; index < RACE_RECORDS; ++index) {
          nacar::log::error("race {} {}", worker, index);
        }
      });
    }
    for (auto round = std::size_t{0}; round < SWAP_ROUNDS; ++round) {
      nacar::log::configure(
          nacar::log::LogConfig{.sink = (round % 2 == 0) ? second : first,
                                .clock = clock,
                                .level = Level::error});
    }
  }

  const auto firstRecords = first.records();
  const auto secondRecords = second.records();
  auto captured = std::set<std::string>{};
  for (const auto& record : firstRecords) {
    captured.insert(record.message);
  }
  for (const auto& record : secondRecords) {
    captured.insert(record.message);
  }
  CHECK(firstRecords.size() + secondRecords.size() ==
        RACE_WORKERS * RACE_RECORDS);
  CHECK(captured.size() == firstRecords.size() + secondRecords.size());
}

TEST_CASE("configure racing with logging threads never delivers a record below "
          "the level it was configured with")
{
  if (!compiledIn(Level::warn)) {
    SKIP("warn calls are compiled out by NACAR_LOG_MIN_LEVEL");
  }
  auto sink = nacar::test::CaptureSink{};
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = sink,
                                                       .clock = clock,
                                                       .level = Level::warn}};
  {
    auto workers = std::vector<std::jthread>{};
    for (auto worker = std::size_t{0}; worker < RACE_WORKERS; ++worker) {
      workers.emplace_back([worker] {
        for (auto index = std::size_t{0}; index < RACE_RECORDS; ++index) {
          nacar::log::warn("toggle {} {}", worker, index);
        }
      });
    }
    for (auto round = std::size_t{0}; round < SWAP_ROUNDS; ++round) {
      nacar::log::configure(nacar::log::LogConfig{.sink = sink,
                                                  .clock = clock,
                                                  .level = (round % 2 == 0)
                                                               ? Level::warn
                                                               : Level::error});
    }
  }

  const auto records = sink.records();
  auto captured = std::set<std::string>{};
  for (const auto& record : records) {
    CHECK(record.level == Level::warn);
    captured.insert(record.message);
  }
  CHECK(records.size() <= RACE_WORKERS * RACE_RECORDS);
  CHECK(captured.size() == records.size());
}

TEST_CASE("configure changes the level while four threads log at a level that "
          "stays enabled")
{
  if (!compiledIn(Level::info)) {
    SKIP("info calls are compiled out by NACAR_LOG_MIN_LEVEL");
  }
  auto sink = nacar::test::CaptureSink{};
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)};
  const auto scope = ConfigScope{nacar::log::LogConfig{.sink = sink,
                                                       .clock = clock,
                                                       .level = Level::info}};
  auto disabled = std::atomic<std::size_t>{0};
  {
    auto workers = std::vector<std::jthread>{};
    for (auto worker = std::size_t{0}; worker < RACE_WORKERS; ++worker) {
      workers.emplace_back([worker, &disabled] {
        for (auto index = std::size_t{0}; index < RACE_RECORDS; ++index) {
          if (!nacar::log::detail::enabled(Level::info)) {
            disabled.fetch_add(1);
          }
          nacar::log::info("worker {} record {}", worker, index);
        }
      });
    }
    for (auto round = std::size_t{0}; round < SWAP_ROUNDS; ++round) {
      nacar::log::configure(
          nacar::log::LogConfig{.sink = sink,
                                .clock = clock,
                                .level = LEVELS_KEEPING_INFO.at(
                                    round % LEVELS_KEEPING_INFO.size())});
    }
  }

  CHECK(disabled.load() == 0U);
  const auto records = sink.records();
  REQUIRE(records.size() == RACE_WORKERS * RACE_RECORDS);
  auto captured = std::set<std::string>{};
  for (const auto& record : records) {
    CHECK(record.level == Level::info);
    captured.insert(record.message);
  }
  auto expected = std::set<std::string>{};
  for (auto worker = std::size_t{0}; worker < RACE_WORKERS; ++worker) {
    for (auto index = std::size_t{0}; index < RACE_RECORDS; ++index) {
      expected.insert(fmt::format("worker {} record {}", worker, index));
    }
  }
  CHECK(captured.size() == records.size());
  CHECK(captured == expected);
}
