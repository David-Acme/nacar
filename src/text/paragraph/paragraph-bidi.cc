#include "text/paragraph/paragraph-bidi.hxx"

#include "text/paragraph/paragraph-allocator.hxx"
#include "text/paragraph/paragraph-errors.hxx"
#include "text/paragraph/paragraph-types.hxx"

#include <SheenBidi/SBAlgorithm.h>
#include <SheenBidi/SBBase.h>
#include <SheenBidi/SBCodepointSequence.h>
#include <SheenBidi/SBLine.h>
#include <SheenBidi/SBParagraph.h>
#include <SheenBidi/SBRun.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string_view>
#include <vector>

namespace nacar::text
{
struct BidiParagraph::Impl
{
  SBCodepointSequence sequence{};
  SBAlgorithmRef algorithm = nullptr;
  SBParagraphRef paragraph = nullptr;
  std::size_t length = 0;
  bool rtl = false;

  void release() noexcept
  {
    if (paragraph != nullptr) {
      SBParagraphRelease(paragraph);
      paragraph = nullptr;
    }
    if (algorithm != nullptr) {
      SBAlgorithmRelease(algorithm);
      algorithm = nullptr;
    }
    length = 0;
    rtl = false;
  }
};

BidiParagraph::BidiParagraph() : impl_{std::make_unique<Impl>()} {}

BidiParagraph::BidiParagraph(BidiParagraph&& other) noexcept = default;

BidiParagraph&
BidiParagraph::operator=(BidiParagraph&& other) noexcept = default;

BidiParagraph::~BidiParagraph()
{
  if (impl_) {
    impl_->release();
  }
}

Result<void> BidiParagraph::analyze(std::string_view text,
                                    ParagraphDirection direction)
{
  if (!detail::installSheenBidiAllocator()) {
    return fail(paragraph_errors::BIDI_FAILED);
  }
  impl_->release();
  impl_->sequence = SBCodepointSequence{.stringEncoding = SBStringEncodingUTF8,
                                        .stringBuffer = text.data(),
                                        .stringLength = text.size()};
  impl_->algorithm = SBAlgorithmCreate(&impl_->sequence);
  if (impl_->algorithm == nullptr) {
    return fail(paragraph_errors::BIDI_FAILED);
  }
  const auto baseLevel = direction == ParagraphDirection::ltr ? SBLevel{0}
                         : direction == ParagraphDirection::rtl
                             ? SBLevel{1}
                             : static_cast<SBLevel>(SBLevelDefaultLTR);
  impl_->paragraph =
      SBAlgorithmCreateParagraph(impl_->algorithm, 0, text.size(), baseLevel);
  if (impl_->paragraph == nullptr) {
    impl_->release();
    return fail(paragraph_errors::BIDI_FAILED);
  }
  if (SBParagraphGetLength(impl_->paragraph) != text.size()) {
    impl_->release();
    return fail(paragraph_errors::MULTIPLE_PARAGRAPHS);
  }
  impl_->length = text.size();
  impl_->rtl = (SBParagraphGetBaseLevel(impl_->paragraph) & 1U) != 0;
  return {};
}

bool BidiParagraph::rightToLeft() const noexcept
{
  return impl_->rtl;
}

std::span<const std::uint8_t> BidiParagraph::levels() const noexcept
{
  if (impl_->paragraph == nullptr) {
    return {};
  }
  return {SBParagraphGetLevelsPtr(impl_->paragraph), impl_->length};
}

Result<void> BidiParagraph::visualRuns(LineSpan span,
                                       std::vector<BidiRun>& runs) const
{
  runs.clear();
  const auto line =
      SBParagraphCreateLine(impl_->paragraph, span.begin,
                            static_cast<std::size_t>(span.end - span.begin));
  if (line == nullptr) {
    return fail(paragraph_errors::BIDI_FAILED);
  }
  const auto count = SBLineGetRunCount(line);
  const auto* ordered = SBLineGetRunsPtr(line);
  runs.reserve(count);
  for (std::size_t index = 0; index < count; ++index) {
    runs.push_back(
        BidiRun{.begin = static_cast<std::uint32_t>(ordered[index].offset),
                .length = static_cast<std::uint32_t>(ordered[index].length),
                .level = ordered[index].level});
  }
  SBLineRelease(line);
  return {};
}
}
