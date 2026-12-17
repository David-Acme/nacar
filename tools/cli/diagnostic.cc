#include "cli/diagnostic.hxx"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fmt/base.h>
#include <nacar/base/error/result.hxx>
#include <nacar/base/json/writer.hxx>
#include <string>
#include <vector>

namespace nacar::cli
{
namespace
{
constexpr std::int64_t JSON_VERSION = 1;

void writeNumber(json::Writer& writer, std::size_t value)
{
  if (value == 0) {
    writer.null();
  }
  else {
    writer.integer(static_cast<std::int64_t>(value));
  }
}
}

void printDiagnostics(std::FILE* out,
                      const std::vector<Diagnostic>& diagnostics)
{
  for (const auto& diagnostic : diagnostics) {
    if (diagnostic.line == 0) {
      fmt::print(out, "{}: ", diagnostic.file);
    }
    else {
      fmt::print(out, "{}:{}:{}: ", diagnostic.file, diagnostic.line,
                 diagnostic.column);
    }
    if (!diagnostic.path.empty()) {
      fmt::print(out, "{}: ", diagnostic.path);
    }
    fmt::print(out, "{} [{}]", diagnostic.definition->message,
               diagnostic.definition->code);
    if (!diagnostic.detail.empty()) {
      fmt::print(out, ": {}", diagnostic.detail);
    }
    fmt::print(out, "\n");
  }
}

Result<std::string> diagnosticsJson(const std::vector<Diagnostic>& diagnostics)
{
  auto writer = json::Writer{};
  writer.beginObject();
  writer.key("version");
  writer.integer(JSON_VERSION);
  writer.key("diagnostics");
  writer.beginArray();
  for (const auto& diagnostic : diagnostics) {
    writer.beginObject();
    writer.key("file");
    writer.string(diagnostic.file);
    if (!diagnostic.path.empty()) {
      writer.key("path");
      writer.string(diagnostic.path);
    }
    writer.key("line");
    writeNumber(writer, diagnostic.line);
    writer.key("column");
    writeNumber(writer, diagnostic.column);
    writer.key("endLine");
    writeNumber(writer, diagnostic.endLine);
    writer.key("endColumn");
    writeNumber(writer, diagnostic.endColumn);
    writer.key("code");
    writer.string(diagnostic.definition->code);
    writer.key("message");
    writer.string(diagnostic.definition->message);
    writer.key("detail");
    writer.string(diagnostic.detail);
    writer.endObject();
  }
  writer.endArray();
  writer.endObject();
  return writer.finish();
}
}
