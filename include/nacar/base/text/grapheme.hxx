#pragma once

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <nacar/base/error/result.hxx>
#include <string_view>

namespace nacar
{
class GraphemeRange
{
public:
  class Iterator
  {
  public:
    using iterator_category = std::input_iterator_tag;
    using iterator_concept = std::forward_iterator_tag;
    using value_type = std::string_view;
    using difference_type = std::ptrdiff_t;
    using reference = std::string_view;

    Iterator() = default;

    std::string_view operator*() const;
    Iterator& operator++();
    Iterator operator++(int);

    friend bool operator==(const Iterator& left, const Iterator& right)
    {
      return left.start_ == right.start_;
    }

  private:
    friend class GraphemeRange;

    Iterator(std::string_view text, std::size_t position);
    void advance();

    std::string_view text_;
    std::size_t start_ = 0;
    std::size_t stop_ = 0;
    std::size_t cursor_ = 0;
    std::int32_t state_ = 0;
  };

  Iterator begin() const;
  Iterator end() const;

private:
  friend Result<GraphemeRange> graphemes(std::string_view text);

  explicit GraphemeRange(std::string_view text);

  std::string_view text_;
};

Result<GraphemeRange> graphemes(std::string_view text);
Result<std::size_t> nextGraphemeBoundary(std::string_view text,
                                         std::size_t offset);
Result<std::size_t> previousGraphemeBoundary(std::string_view text,
                                             std::size_t offset);
Result<std::size_t> graphemeCount(std::string_view text);
}
