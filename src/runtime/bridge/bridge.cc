#include "runtime/bridge/bridge.hxx"

#include "frame/text-store.hxx"
#include "runtime/bridge/bridge-errors.hxx"
#include "runtime/catalog/element-catalog.hxx"
#include "runtime/vm/machine.hxx"
#include "runtime/vm/program.hxx"
#include "scene/scene.hxx"

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/style.hxx>
#include <optional>
#include <span>
#include <string>
#include <tl/expected.hpp>

namespace nacar::bridge
{
namespace
{
inline constexpr std::uint32_t GEOMETRY_PART = 1;
inline constexpr std::uint32_t FILL_PART = 2;
inline constexpr std::uint32_t CORNERS_PART = 4;
inline constexpr std::uint32_t TEXT_PART = 8;

Result<std::optional<scene::NodeKind>> kindOf(const vm::Element& element)
{
  if (element.role == vm::ElementRole::state) {
    return std::optional<scene::NodeKind>{};
  }
  if (!element.catalogIndex) {
    return std::optional<scene::NodeKind>{scene::NodeKind::group};
  }
  const auto name = catalog::catalogElements()[*element.catalogIndex].name;
  if (name == "Rect") {
    return std::optional<scene::NodeKind>{scene::NodeKind::rect};
  }
  if (name == "Text") {
    return std::optional<scene::NodeKind>{scene::NodeKind::text};
  }
  if (name == "Item" || name == "Toggle") {
    return std::optional<scene::NodeKind>{scene::NodeKind::group};
  }
  return fail(bridge_errors::UNSUPPORTED_ELEMENT, std::string{name});
}

std::uint32_t partsOf(const scene::NodeKind kind, const std::uint32_t local)
{
  if (local < catalog::ITEM_PROPERTY_COUNT) {
    return GEOMETRY_PART;
  }
  if (kind == scene::NodeKind::rect && local == catalog::RECT_RADIUS_LOCAL) {
    return CORNERS_PART;
  }
  if (kind == scene::NodeKind::text &&
      (local == catalog::TEXT_TEXT_LOCAL ||
       local == catalog::TEXT_FONT_SIZE_LOCAL)) {
    return TEXT_PART;
  }
  if (kind == scene::NodeKind::rect && local == catalog::RECT_COLOR_LOCAL) {
    return FILL_PART;
  }
  if (kind == scene::NodeKind::text && local == catalog::TEXT_COLOR_LOCAL) {
    return FILL_PART;
  }
  return 0;
}

std::uint32_t allPartsOf(const scene::NodeKind kind)
{
  if (kind == scene::NodeKind::rect) {
    return GEOMETRY_PART | FILL_PART | CORNERS_PART;
  }
  if (kind == scene::NodeKind::text) {
    return GEOMETRY_PART | FILL_PART | TEXT_PART;
  }
  return GEOMETRY_PART;
}

scene::Color colorOf(const std::uint32_t packed)
{
  return scene::Color{.red = static_cast<std::uint8_t>(packed >> 24U),
                      .green = static_cast<std::uint8_t>(packed >> 16U),
                      .blue = static_cast<std::uint8_t>(packed >> 8U),
                      .alpha = static_cast<std::uint8_t>(packed)};
}
}

Bridge::Bridge(const CreateParams& params)
    : machine_{&params.machine}, scene_{&params.scene}, text_{&params.text},
      font_{params.font}
{
}

Result<Bridge> Bridge::create(const CreateParams& params)
{
  const auto& program = params.machine.program();
  auto roots = std::size_t{0};
  for (const auto& element : program.elements) {
    if (element.parent == vm::NO_PARENT &&
        element.role == vm::ElementRole::visual) {
      ++roots;
    }
  }
  if (roots == 0) {
    return fail(bridge_errors::NO_ROOT);
  }
  if (roots > 1) {
    return fail(bridge_errors::MULTIPLE_ROOTS);
  }
  auto bridge = Bridge{params};
  if (auto indexed = bridge.index(program); !indexed) {
    return tl::unexpected(indexed.error());
  }
  if (auto built = bridge.build(); !built) {
    return tl::unexpected(built.error());
  }
  return bridge;
}

Result<void> Bridge::index(const vm::Program& program)
{
  elements_ = program.elements;
  const auto count = static_cast<std::uint32_t>(elements_.size());
  const auto slots = static_cast<std::uint32_t>(program.slotTypes.size());
  kinds_.resize(count);
  nodes_.resize(count);
  texts_.resize(count);
  dirty_.assign(count, 0);
  dirtyList_.reserve(count);
  partsOfSlot_.assign(slots, 0);
  ownerOfSlot_.assign(slots, 0);
  for (auto element = std::uint32_t{0}; element < count; ++element) {
    auto kind = kindOf(elements_[element]);
    if (!kind) {
      return tl::unexpected(kind.error());
    }
    kinds_[element] = *kind;
    const auto first = elements_[element].firstSlot;
    const auto end =
        element + 1 < count ? elements_[element + 1].firstSlot : slots;
    const auto elementKind = *kind;
    for (auto slot = first; slot < end; ++slot) {
      ownerOfSlot_[slot] = element;
      if (elementKind) {
        partsOfSlot_[slot] = partsOf(*elementKind, slot - first);
      }
    }
  }
  membersStart_.assign(slots + 1, 0);
  for (auto slot = std::uint32_t{0}; slot < slots; ++slot) {
    ++membersStart_[program.groups[slot] + 1];
  }
  for (auto position = std::uint32_t{0}; position < slots; ++position) {
    membersStart_[position + 1] += membersStart_[position];
  }
  members_.assign(slots, 0);
  auto cursor = membersStart_;
  for (auto slot = std::uint32_t{0}; slot < slots; ++slot) {
    members_[cursor[program.groups[slot]]++] = slot;
  }
  return {};
}

Result<void> Bridge::build()
{
  const auto count = static_cast<std::uint32_t>(elements_.size());
  scene_->setResourceRelease(text_->releaseOf());
  for (auto element = std::uint32_t{0}; element < count; ++element) {
    const auto kind = kinds_[element];
    if (!kind) {
      continue;
    }
    if (elements_[element].parent == vm::NO_PARENT) {
      nodes_[element] = scene_->root();
      continue;
    }
    auto node = scene_->createNode(*kind);
    if (!node) {
      removeCreated(element);
      return tl::unexpected(node.error());
    }
    nodes_[element] = *node;
    if (auto attached = scene_->appendChild(nodes_[elements_[element].parent],
                                            nodes_[element]);
        !attached) {
      removeCreated(element + 1);
      return tl::unexpected(attached.error());
    }
    if (*kind == scene::NodeKind::text) {
      if (auto bound = bindText(element); !bound) {
        removeCreated(element + 1);
        return tl::unexpected(bound.error());
      }
    }
  }
  for (auto element = count; element-- > 0;) {
    const auto kind = kinds_[element];
    if (!kind) {
      continue;
    }
    if (auto updated = update(element, allPartsOf(*kind)); !updated) {
      removeCreated(count);
      return tl::unexpected(updated.error());
    }
  }
  return {};
}

void Bridge::removeCreated(const std::uint32_t upTo)
{
  for (auto element = upTo; element-- > 0;) {
    if (kinds_[element] && elements_[element].parent != vm::NO_PARENT) {
      static_cast<void>(scene_->removeSubtree(nodes_[element]));
    }
  }
}

Result<void> Bridge::bindText(const std::uint32_t element)
{
  const auto node = nodes_[element];
  if (auto set = scene_->setResource(node, element); !set) {
    return tl::unexpected(set.error());
  }
  if (auto set = scene_->setPaintExtent(node, text_->extentOf(element)); !set) {
    return tl::unexpected(set.error());
  }
  return scene_->setMeasure(node, text_->measureOf(element));
}

Result<void> Bridge::apply(std::span<const std::uint32_t> changedSlots)
{
  for (const auto representative : changedSlots) {
    for (auto position = membersStart_[representative];
         position < membersStart_[representative + 1]; ++position) {
      const auto slot = members_[position];
      const auto parts = partsOfSlot_[slot];
      if (parts == 0) {
        continue;
      }
      const auto element = ownerOfSlot_[slot];
      if (dirty_[element] == 0) {
        dirtyList_.push_back(element);
      }
      dirty_[element] |= parts;
    }
  }
  auto result = Result<void>{};
  for (const auto element : dirtyList_) {
    if (result) {
      if (auto updated = update(element, dirty_[element]); !updated) {
        result = tl::unexpected(updated.error());
      }
    }
    dirty_[element] = 0;
  }
  dirtyList_.clear();
  return result;
}

Result<void> Bridge::update(const std::uint32_t element,
                            const std::uint32_t parts)
{
  const auto node = nodes_[element];
  const auto first = elements_[element].firstSlot;
  if ((parts & GEOMETRY_PART) != 0) {
    auto style = styleOf(element);
    if (!style) {
      return tl::unexpected(style.error());
    }
    if (auto set = scene_->setStyle(node, *style); !set) {
      return tl::unexpected(set.error());
    }
  }
  if ((parts & FILL_PART) != 0) {
    const auto local = kinds_[element] == scene::NodeKind::text
                           ? catalog::TEXT_COLOR_LOCAL
                           : catalog::RECT_COLOR_LOCAL;
    auto packed = machine_->color(first + local);
    if (!packed) {
      return tl::unexpected(packed.error());
    }
    if (auto set = scene_->setFill(node, colorOf(*packed)); !set) {
      return tl::unexpected(set.error());
    }
  }
  if ((parts & CORNERS_PART) != 0) {
    auto radius = lengthAt(first + catalog::RECT_RADIUS_LOCAL);
    if (!radius) {
      return tl::unexpected(radius.error());
    }
    const auto value = radius->value;
    if (auto set =
            scene_->setCorners(node, scene::Corners{.topLeft = value,
                                                    .topRight = value,
                                                    .bottomRight = value,
                                                    .bottomLeft = value});
        !set) {
      return tl::unexpected(set.error());
    }
  }
  if ((parts & TEXT_PART) != 0) {
    if (auto written = updateText(element); !written) {
      return tl::unexpected(written.error());
    }
  }
  return {};
}

Result<void> Bridge::updateText(const std::uint32_t element)
{
  const auto first = elements_[element].firstSlot;
  auto text = machine_->text(first + catalog::TEXT_TEXT_LOCAL);
  if (!text) {
    return tl::unexpected(text.error());
  }
  auto sizeMicro = machine_->number(first + catalog::TEXT_FONT_SIZE_LOCAL);
  if (!sizeMicro) {
    return tl::unexpected(sizeMicro.error());
  }
  auto& state = texts_[element];
  if (state.written && state.sizeMicro == *sizeMicro && state.text == *text) {
    return {};
  }
  const auto sizeDp = static_cast<float>(*sizeMicro) /
                      static_cast<float>(catalog::MICRO_PER_DP);
  if (auto set = text_->setText(frame::TextSpec{.resource = element,
                                                .font = font_,
                                                .sizeDp = sizeDp,
                                                .text = *text});
      !set) {
    return tl::unexpected(set.error());
  }
  ++textWrites_;
  state.text.assign(*text);
  state.sizeMicro = *sizeMicro;
  state.written = true;
  return scene_->setMeasure(nodes_[element], text_->measureOf(element));
}

Result<nacar::Style> Bridge::styleOf(const std::uint32_t element) const
{
  auto style = nacar::Style{};
  const auto first = elements_[element].firstSlot;
  if (elements_[element].parent != vm::NO_PARENT) {
    style.positionType = nacar::PositionType::absolute;
    if (isExplicit(element, catalog::ITEM_INSET_LOCAL)) {
      auto inset = lengthAt(first + catalog::ITEM_INSET_LOCAL);
      if (!inset) {
        return tl::unexpected(inset.error());
      }
      style.inset.left = *inset;
      style.inset.top = *inset;
      style.inset.right = *inset;
      style.inset.bottom = *inset;
    }
    else {
      auto left = lengthAt(first + catalog::ITEM_X_LOCAL);
      if (!left) {
        return tl::unexpected(left.error());
      }
      auto top = lengthAt(first + catalog::ITEM_Y_LOCAL);
      if (!top) {
        return tl::unexpected(top.error());
      }
      style.inset.left = *left;
      style.inset.top = *top;
    }
  }
  if (isExplicit(element, catalog::ITEM_WIDTH_LOCAL)) {
    auto width = lengthAt(first + catalog::ITEM_WIDTH_LOCAL);
    if (!width) {
      return tl::unexpected(width.error());
    }
    style.width = *width;
  }
  if (isExplicit(element, catalog::ITEM_HEIGHT_LOCAL)) {
    auto height = lengthAt(first + catalog::ITEM_HEIGHT_LOCAL);
    if (!height) {
      return tl::unexpected(height.error());
    }
    style.height = *height;
  }
  return style;
}

Result<nacar::Length> Bridge::lengthAt(const std::uint32_t slot) const
{
  const auto micro = machine_->number(slot);
  if (!micro) {
    return tl::unexpected(micro.error());
  }
  return nacar::Length{.unit = nacar::LengthUnit::points,
                       .value = static_cast<float>(*micro) /
                                static_cast<float>(catalog::MICRO_PER_DP)};
}

bool Bridge::isExplicit(const std::uint32_t element,
                        const std::uint32_t local) const
{
  return (elements_[element].explicitMask & (std::uint32_t{1} << local)) != 0;
}

Result<scene::NodeHandle> Bridge::nodeOf(const std::uint32_t element) const
{
  if (element >= nodes_.size()) {
    return fail(bridge_errors::UNKNOWN_ELEMENT);
  }
  if (!kinds_[element]) {
    return fail(bridge_errors::NO_NODE);
  }
  return nodes_[element];
}

std::uint64_t Bridge::textWrites() const noexcept
{
  return textWrites_;
}
}
