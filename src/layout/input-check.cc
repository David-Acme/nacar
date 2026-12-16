#include "layout/input-check.hxx"

#include <cmath>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-errors.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <type_traits>
#include <utility>
#include <vector>

namespace nacar::layout_detail
{
namespace
{
struct LengthRule
{
  bool automatic = false;
  bool negative = false;
};

inline constexpr LengthRule SIZE_RULE{.automatic = true, .negative = false};
inline constexpr LengthRule FIXED_RULE{.automatic = false, .negative = false};
inline constexpr LengthRule OFFSET_RULE{.automatic = true, .negative = true};

enum class AlignUse : std::uint8_t
{
  items,
  self,
  content
};

bool allowsAlign(Align value, AlignUse use)
{
  switch (value) {
    case Align::automatic:
      return use == AlignUse::self;
    case Align::flexStart:
    case Align::center:
    case Align::flexEnd:
    case Align::stretch:
      return true;
    case Align::baseline:
      return use != AlignUse::content;
    case Align::spaceBetween:
    case Align::spaceAround:
    case Align::spaceEvenly:
      return use == AlignUse::content;
  }
  return false;
}

template <typename Enum>
bool isKnown(Enum value, Enum last)
{
  using Underlying = std::underlying_type_t<Enum>;
  return static_cast<Underlying>(value) <= static_cast<Underlying>(last);
}

std::string joined(std::string_view prefix, std::string_view suffix)
{
  return std::string{prefix} + "." + std::string{suffix};
}

class Checker
{
public:
  template <auto LAST>
  void enumValue(std::string_view field, decltype(LAST) value)
  {
    if (!isKnown(value, LAST)) {
      reject(field, layout_errors::UNKNOWN_VALUE);
    }
  }

  template <AlignUse USE>
  void alignment(std::string_view field, Align value)
  {
    if (!isKnown(value, Align::spaceEvenly)) {
      reject(field, layout_errors::UNKNOWN_VALUE);
    }
    else if (!allowsAlign(value, USE)) {
      reject(field, layout_errors::UNSUPPORTED_VALUE);
    }
  }

  template <LengthRule RULE>
  void length(std::string_view field, Length value)
  {
    if (!isKnown(value.unit, LengthUnit::automatic)) {
      reject(field, layout_errors::UNKNOWN_VALUE);
    }
    else if (value.unit == LengthUnit::automatic) {
      if (!RULE.automatic) {
        reject(field, layout_errors::UNSUPPORTED_UNIT);
      }
      else if (value.value != 0.0F) {
        reject(field, layout_errors::UNSUPPORTED_VALUE);
      }
    }
    else {
      number<RULE.negative>(field, value.value);
    }
  }

  template <LengthRule RULE>
  void optionalLength(std::string_view field,
                      const std::optional<Length>& value)
  {
    if (value.has_value()) {
      length<RULE>(field, *value);
    }
  }

  void optionalPoints(std::string_view field, const std::optional<float>& value)
  {
    if (value.has_value()) {
      number<false>(field, *value);
    }
  }

  template <LengthRule RULE>
  void lengths(std::string_view field, const Edges<Length>& edges)
  {
    length<RULE>(joined(field, "left"), edges.left);
    length<RULE>(joined(field, "top"), edges.top);
    length<RULE>(joined(field, "right"), edges.right);
    length<RULE>(joined(field, "bottom"), edges.bottom);
    optionalLength<RULE>(joined(field, "start"), edges.start);
    optionalLength<RULE>(joined(field, "end"), edges.end);
  }

  void points(std::string_view field, const Edges<float>& edges)
  {
    number<false>(joined(field, "left"), edges.left);
    number<false>(joined(field, "top"), edges.top);
    number<false>(joined(field, "right"), edges.right);
    number<false>(joined(field, "bottom"), edges.bottom);
    optionalPoints(joined(field, "start"), edges.start);
    optionalPoints(joined(field, "end"), edges.end);
  }

  void gap(std::string_view field, const Gap& value)
  {
    length<FIXED_RULE>(joined(field, "row"), value.row);
    length<FIXED_RULE>(joined(field, "column"), value.column);
  }

  template <bool ALLOW_NEGATIVE>
  void number(std::string_view field, float value)
  {
    if (!std::isfinite(value)) {
      reject(field, layout_errors::NOT_FINITE);
    }
    else if (!ALLOW_NEGATIVE && value < 0.0F) {
      reject(field, layout_errors::NEGATIVE);
    }
  }

  void positive(std::string_view field, float value)
  {
    if (!std::isfinite(value)) {
      reject(field, layout_errors::NOT_FINITE);
    }
    else if (value <= 0.0F) {
      reject(field, layout_errors::NOT_POSITIVE);
    }
  }

  void optionalNonNegative(std::string_view field,
                           const std::optional<float>& value)
  {
    if (value.has_value()) {
      number<false>(field, *value);
    }
  }

  void aspectRatio(const std::optional<float>& value)
  {
    if (value.has_value()) {
      positive("aspectRatio", *value);
    }
  }

  void computeDirection(Direction value)
  {
    if (!isKnown(value, Direction::rtl)) {
      reject("direction", layout_errors::UNKNOWN_VALUE);
    }
    else if (value == Direction::inherit) {
      reject("direction", layout_errors::UNSUPPORTED_VALUE);
    }
  }

  Result<void> finish(const ErrorDefinition& definition)
  {
    if (fields_.empty()) {
      return {};
    }
    return tl::unexpected<Error>{Error{.definition = &definition,
                                       .detail = {},
                                       .fields = std::move(fields_)}};
  }

private:
  void reject(std::string_view field, const ErrorDefinition& rule)
  {
    fields_.push_back(FieldError{.field = std::string{field}, .rule = &rule});
  }

  std::vector<FieldError> fields_;
};
}

Result<void> checkStyle(const Style& style)
{
  auto checker = Checker{};
  checker.enumValue<Display::none>("display", style.display);
  checker.enumValue<PositionType::absolute>("positionType", style.positionType);
  checker.lengths<OFFSET_RULE>("inset", style.inset);
  checker.enumValue<FlexDirection::rowReverse>("flexDirection",
                                               style.flexDirection);
  checker.enumValue<Wrap::wrapReverse>("wrap", style.wrap);
  checker.enumValue<Justify::spaceEvenly>("justifyContent",
                                          style.justifyContent);
  checker.alignment<AlignUse::items>("alignItems", style.alignItems);
  checker.alignment<AlignUse::self>("alignSelf", style.alignSelf);
  checker.alignment<AlignUse::content>("alignContent", style.alignContent);
  checker.number<false>("flexGrow", style.flexGrow);
  checker.number<false>("flexShrink", style.flexShrink);
  checker.length<SIZE_RULE>("flexBasis", style.flexBasis);
  checker.length<SIZE_RULE>("width", style.width);
  checker.length<SIZE_RULE>("height", style.height);
  checker.length<SIZE_RULE>("minWidth", style.minWidth);
  checker.length<SIZE_RULE>("minHeight", style.minHeight);
  checker.length<SIZE_RULE>("maxWidth", style.maxWidth);
  checker.length<SIZE_RULE>("maxHeight", style.maxHeight);
  checker.aspectRatio(style.aspectRatio);
  checker.lengths<OFFSET_RULE>("margin", style.margin);
  checker.lengths<FIXED_RULE>("padding", style.padding);
  checker.points("border", style.border);
  checker.gap("gap", style.gap);
  checker.enumValue<Overflow::scroll>("overflow", style.overflow);
  checker.enumValue<Direction::rtl>("direction", style.direction);
  return checker.finish(layout_errors::INVALID_STYLE);
}

Result<void> checkOptions(const ComputeOptions& options)
{
  auto checker = Checker{};
  checker.computeDirection(options.direction);
  checker.positive("pointScale", options.pointScale);
  checker.optionalNonNegative("availableWidth", options.availableWidth);
  checker.optionalNonNegative("availableHeight", options.availableHeight);
  return checker.finish(layout_errors::INVALID_OPTIONS);
}
}
