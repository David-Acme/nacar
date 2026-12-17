#pragma once

#include "text/paragraph/paragraph-types.hxx"

#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string_view>
#include <vector>

namespace nacar::text
{
struct BidiRun
{
  std::uint32_t begin;
  std::uint32_t length;
  std::uint8_t level;
};

struct LineSpan
{
  std::uint32_t begin;
  std::uint32_t end;
};

class BidiParagraph
{
public:
  BidiParagraph();
  BidiParagraph(BidiParagraph&& other) noexcept;
  BidiParagraph& operator=(BidiParagraph&& other) noexcept;
  BidiParagraph(const BidiParagraph&) = delete;
  BidiParagraph& operator=(const BidiParagraph&) = delete;
  ~BidiParagraph();

  Result<void> analyze(std::string_view text, ParagraphDirection direction);
  bool rightToLeft() const noexcept;
  std::span<const std::uint8_t> levels() const noexcept;
  Result<void> visualRuns(LineSpan span, std::vector<BidiRun>& runs) const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
}
