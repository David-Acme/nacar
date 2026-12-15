#include "compiler/syntax/lexer.hxx"
#include "compiler/syntax/line-index.hxx"
#include "compiler/syntax/syntax-tree.hxx"
#include "compiler/syntax/token-kind.hxx"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

namespace
{
void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

void checkDiagnosticsCoverErrors(const nacar::syntax::LexOutput& output)
{
  for (const auto& lexeme : output.lexemes) {
    if (lexeme.kind != nacar::syntax::TokenKind::error) {
      continue;
    }
    auto covered = false;
    for (const auto& diagnostic : output.diagnostics) {
      covered = covered || (diagnostic.begin >= lexeme.begin &&
                            diagnostic.begin < lexeme.begin + lexeme.length);
    }
    require(covered);
  }
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto bytes = std::string(data, data + size);
  const auto lexed = nacar::syntax::lex(bytes);
  require(lexed.has_value() == (size <= nacar::syntax::MAX_SOURCE_BYTES));
  if (!lexed.has_value()) {
    return 0;
  }
  checkDiagnosticsCoverErrors(*lexed);

  const auto tree = nacar::syntax::buildTokenList(bytes, lexed->lexemes);
  require(tree.has_value());
  require(tree->root().text() == bytes);

  const auto lines = nacar::syntax::LineIndex{bytes};
  require(
      lines.lineColumnOf(static_cast<std::uint32_t>(bytes.size())).has_value());
  return 0;
}
