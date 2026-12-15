#include "compiler/syntax/lexer.hxx"
#include "compiler/syntax/parser.hxx"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace
{
void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto bytes = std::string(data, data + size);
  const auto parsed = nacar::syntax::parse(bytes);
  require(parsed.has_value() == (size <= nacar::syntax::MAX_SOURCE_BYTES));
  if (!parsed.has_value()) {
    return 0;
  }
  require(parsed->tree.root().text() == bytes);
  require(parsed->diagnostics.size() <= nacar::syntax::MAX_PARSE_DIAGNOSTICS);
  for (const auto& diagnostic : parsed->diagnostics) {
    require(diagnostic.code != nullptr);
    require(diagnostic.begin + diagnostic.length <= bytes.size());
  }
  return 0;
}
