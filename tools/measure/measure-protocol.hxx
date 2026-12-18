#pragma once

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <string_view>

namespace nacar::measure
{
enum class RecordKind : std::uint8_t
{
  firstFrame,
  frames,
};

struct ReportRecord
{
  RecordKind kind = RecordKind::firstFrame;
  std::uint64_t count = 0;
};

Result<ReportRecord> parseReportRecord(std::string_view line);
}
