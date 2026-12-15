#include <cstdint>
#include <cstdio>
#include <nacar/base/log/level.hxx>
#include <nacar/base/log/log.hxx>
#include <nacar/base/time/instant.hxx>
#include <string_view>

namespace
{
constexpr std::int64_t SAMPLE_EPOCH_MS = 1797262200123;

void writeRecord(nacar::log::Sink& sink)
{
  const auto record =
      nacar::log::Record{.level = nacar::log::Level::error,
                         .at = nacar::instantFromEpochMs(SAMPLE_EPOCH_MS),
                         .message = "stderr sink check"};
  const auto text = nacar::log::formatRecord(record);
  static_cast<void>(std::fwrite(text.data(), 1, text.size(), stdout));
  sink.write(record);
}
}

int main(int argc, char* const* argv)
{
  if (argc != 2) {
    return 2;
  }
  const auto scenario = std::string_view{argv[1]};
  if (scenario == "control") {
    return 0;
  }
  if (scenario == "stderr-sink") {
    auto sink = nacar::log::StderrSink{};
    writeRecord(sink);
    return 0;
  }
  if (scenario == "platform-sink") {
    auto sink = nacar::log::PlatformSink{};
    writeRecord(sink);
    return 0;
  }
  return 2;
}
