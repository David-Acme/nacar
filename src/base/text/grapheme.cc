#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/grapheme.hxx>
#include <nacar/base/text/text-errors.hxx>
#include <nacar/base/text/utf8.hxx>
#include <string_view>
#include <tl/expected.hpp>
#include <utf8proc.h>

namespace nacar
{
namespace
{
DecodedCodePoint decodeAt(std::string_view text, std::size_t offset)
{
  const auto decoded = decodeUtf8(text.substr(offset));
  if (!decoded) {
    std::abort();
  }
  return *decoded;
}

std::size_t offsetOf(std::string_view text, std::string_view cluster)
{
  return static_cast<std::size_t>(cluster.data() - text.data());
}
}

GraphemeRange::Iterator::Iterator(std::string_view text, std::size_t position)
    : text_{text}, start_{position}, stop_{position}, cursor_{position}
{
}

std::string_view GraphemeRange::Iterator::operator*() const
{
  return text_.substr(start_, stop_ - start_);
}

GraphemeRange::Iterator& GraphemeRange::Iterator::operator++()
{
  advance();
  return *this;
}

GraphemeRange::Iterator GraphemeRange::Iterator::operator++(int)
{
  auto previous = *this;
  advance();
  return previous;
}

void GraphemeRange::Iterator::advance()
{
  start_ = stop_;
  if (start_ == text_.size()) {
    return;
  }
  auto breakHere = false;
  while (!breakHere) {
    const auto left = decodeAt(text_, cursor_);
    const auto next = cursor_ + left.size;
    if (next == text_.size()) {
      breakHere = true;
    }
    else {
      const auto right = decodeAt(text_, next);
      const auto leftValue = static_cast<std::int32_t>(left.value);
      const auto rightValue = static_cast<std::int32_t>(right.value);
      breakHere =
          utf8proc_grapheme_break_stateful(leftValue, rightValue, &state_);
    }
    cursor_ = next;
  }
  stop_ = cursor_;
}

GraphemeRange::GraphemeRange(std::string_view text) : text_{text} {}

GraphemeRange::Iterator GraphemeRange::begin() const
{
  auto first = Iterator{text_, 0};
  first.advance();
  return first;
}

GraphemeRange::Iterator GraphemeRange::end() const
{
  return Iterator{text_, text_.size()};
}

Result<GraphemeRange> graphemes(std::string_view text)
{
  if (!isValidUtf8(text)) {
    return fail(text_errors::INVALID_UTF8);
  }
  return GraphemeRange{text};
}

Result<std::size_t> nextGraphemeBoundary(std::string_view text,
                                         std::size_t offset)
{
  const auto clusters = graphemes(text);
  if (!clusters) {
    return tl::unexpected<Error>{clusters.error()};
  }
  if (offset >= text.size()) {
    return fail(text_errors::OFFSET_OUT_OF_RANGE);
  }
  for (const auto cluster : *clusters) {
    const auto start = offsetOf(text, cluster);
    if (start == offset) {
      return start + cluster.size();
    }
    if (start > offset) {
      break;
    }
  }
  return fail(text_errors::NOT_A_BOUNDARY);
}

Result<std::size_t> previousGraphemeBoundary(std::string_view text,
                                             std::size_t offset)
{
  const auto clusters = graphemes(text);
  if (!clusters) {
    return tl::unexpected<Error>{clusters.error()};
  }
  if (offset == 0 || offset > text.size()) {
    return fail(text_errors::OFFSET_OUT_OF_RANGE);
  }
  auto previous = std::size_t{0};
  for (const auto cluster : *clusters) {
    const auto start = offsetOf(text, cluster);
    if (start == offset) {
      return previous;
    }
    if (start > offset) {
      break;
    }
    previous = start;
  }
  if (offset == text.size()) {
    return previous;
  }
  return fail(text_errors::NOT_A_BOUNDARY);
}

Result<std::size_t> graphemeCount(std::string_view text)
{
  const auto clusters = graphemes(text);
  if (!clusters) {
    return tl::unexpected<Error>{clusters.error()};
  }
  return static_cast<std::size_t>(std::ranges::distance(*clusters));
}
}
