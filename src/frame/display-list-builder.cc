#include "frame/display-list-builder.hxx"

#include "render/display-list.hxx"
#include "scene/geometry.hxx"
#include "scene/scene.hxx"

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <optional>
#include <tl/expected.hpp>
#include <utility>

namespace nacar::frame
{
namespace
{
constexpr float FULL_OPACITY = 1.0F;
constexpr float HALF = 0.5F;

constexpr auto WARM_JOURNAL_DIVISOR = std::size_t{2};

std::uint8_t scaleAlpha(std::uint8_t alpha, float opacity)
{
  return static_cast<std::uint8_t>(static_cast<float>(alpha) * opacity + HALF);
}

render::Color colorOf(scene::Color colour, float opacity)
{
  return render::Color{
      .red = colour.red,
      .green = colour.green,
      .blue = colour.blue,
      .alpha = scaleAlpha(colour.alpha, opacity),
  };
}

render::Box boxOf(const Frame& frame)
{
  return render::Box{
      .x = frame.x,
      .y = frame.y,
      .width = frame.width,
      .height = frame.height,
  };
}

render::Radii radiiOf(const std::optional<scene::Corners>& corners)
{
  if (!corners.has_value()) {
    return render::Radii{};
  }
  return render::Radii{
      .topLeft = corners->topLeft,
      .topRight = corners->topRight,
      .bottomRight = corners->bottomRight,
      .bottomLeft = corners->bottomLeft,
  };
}

render::RectRecord recordOf(const scene::NodeInfo& info, float opacity,
                            const Frame& clip)
{
  auto rect = render::RectRecord{};
  rect.shape = render::RoundedRect{
      .box = boxOf(info.bounds),
      .radii = radiiOf(info.corners),
  };
  rect.fill = render::Fill{
      .color = colorOf(info.fill.value_or(scene::Color{}), opacity),
      .gradient = std::nullopt,
  };
  if (info.border.has_value()) {
    rect.borderWidth = info.border->width;
    rect.borderColor = colorOf(info.border->colour, opacity);
  }
  rect.clip = render::RoundedRect{
      .box = boxOf(clip),
      .radii = render::Radii{},
  };
  return rect;
}

Inherited childInherited(const Inherited& inherited,
                         const scene::NodeInfo& info, float opacity)
{
  return Inherited{
      .opacity = opacity,
      .clip = info.clipsChildren ? scene::intersect(inherited.clip, info.bounds)
                                 : inherited.clip,
  };
}

Frame surfaceOf(const scene::Viewport& viewport)
{
  return Frame{
      .x = 0.0F,
      .y = 0.0F,
      .width = viewport.width,
      .height = viewport.height,
  };
}
}

Result<void> DisplayListBuilder::build(scene::Scene& scene,
                                       const scene::Viewport& viewport)
{
  epoch_ += 1U;
  scene.takeDisplayChanges(this, changes_);
  const auto warm =
      built_ && tracked_ == &scene && !changes_.resync &&
      viewport.width == viewport_.width &&
      viewport.height == viewport_.height &&
      changes_.nodes.size() * WARM_JOURNAL_DIVISOR <= scene.nodeCount();
  built_ = false;
  auto done = warm ? refresh(scene, viewport) : rebuild(scene, viewport);
  if (!done) {
    return done;
  }
  built_ = true;
  tracked_ = &scene;
  viewport_ = viewport;
  return {};
}

const render::DisplayList& DisplayListBuilder::list() const
{
  return list_;
}

const BuildCounters& DisplayListBuilder::counters() const
{
  return counters_;
}

Result<void> DisplayListBuilder::rebuild(const scene::Scene& scene,
                                         const scene::Viewport& viewport)
{
  list_.order.clear();
  list_.rects.clear();
  list_.shadows.clear();
  list_.masks.clear();
  list_.stops.clear();
  counters_ = BuildCounters{};
  for (auto& slot : slots_) {
    slot = Slot{};
  }
  ancestors_.clear();

  const auto surface = surfaceOf(viewport);
  auto current = scene.root();
  while (true) {
    const auto info = scene.info(current);
    if (!info) {
      return tl::unexpected(info.error());
    }
    const auto inherited =
        ancestors_.empty() ? Inherited{.opacity = FULL_OPACITY, .clip = surface}
                           : ancestors_.back();
    auto judgement = judge(*info, inherited);
    auto& slot = slotAt(current.slot.index);
    slot.owner = current;
    setOutcome(slot, judgement.outcome);
    if (judgement.outcome == Outcome::rect) {
      appendRect(list_, std::move(judgement.record), slot);
    }
    if (judgement.traversed && info->firstChild.has_value()) {
      ancestors_.push_back(childInherited(inherited, *info, judgement.opacity));
      current = *info->firstChild;
      continue;
    }
    auto step = *info;
    while (!step.nextSibling.has_value()) {
      if (!step.parent.has_value()) {
        return {};
      }
      ancestors_.pop_back();
      const auto parent = scene.info(*step.parent);
      if (!parent) {
        return tl::unexpected(parent.error());
      }
      step = *parent;
    }
    current = *step.nextSibling;
  }
}

Result<void> DisplayListBuilder::refresh(const scene::Scene& scene,
                                         const scene::Viewport& viewport)
{
  updates_.clear();
  for (const auto handle : changes_.nodes) {
    auto update = Update{.handle = handle,
                         .alive = scene.hasNode(handle),
                         .judgement = Judgement{}};
    if (update.alive) {
      const auto info = scene.info(handle);
      if (!info) {
        return tl::unexpected(info.error());
      }
      auto judged = judgeNode(scene, handle, *info, viewport);
      if (!judged) {
        return tl::unexpected(judged.error());
      }
      update.judgement = std::move(*judged);
    }
    updates_.push_back(std::move(update));
  }

  auto shape = changes_.shape;
  for (const auto& update : updates_) {
    if (!update.alive) {
      shape = true;
      continue;
    }
    const auto& slot = slotAt(update.handle.slot.index);
    const auto wasRect = slot.owner.has_value() &&
                         *slot.owner == update.handle &&
                         slot.outcome == Outcome::rect;
    if (wasRect != (update.judgement.outcome == Outcome::rect)) {
      shape = true;
    }
  }
  if (shape) {
    return merge(scene);
  }

  for (auto& update : updates_) {
    auto& slot = slotAt(update.handle.slot.index);
    slot.owner = update.handle;
    if (update.judgement.outcome == Outcome::rect) {
      list_.rects[slot.rect] = std::move(update.judgement.record);
    }
    setOutcome(slot, update.judgement.outcome);
  }
  return {};
}

Result<void> DisplayListBuilder::merge(const scene::Scene& scene)
{
  for (auto position = std::size_t{0}; position < updates_.size(); ++position) {
    const auto& update = updates_[position];
    auto& slot = slotAt(update.handle.slot.index);
    if (!update.alive) {
      if (slot.owner.has_value() && *slot.owner == update.handle) {
        retire(slot);
      }
      continue;
    }
    retire(slot);
    slot.owner = update.handle;
    slot.stamp = epoch_;
    slot.update = static_cast<std::uint32_t>(position);
    setOutcome(slot, update.judgement.outcome);
  }

  next_.order.clear();
  next_.rects.clear();
  next_.shadows.clear();
  next_.masks.clear();
  next_.stops.clear();
  scene.forEachInPaintOrder([this](scene::NodeHandle handle, scene::NodeKind,
                                   const Frame&, const std::optional<Frame>&) {
    auto& slot = slotAt(handle.slot.index);
    if (slot.stamp == epoch_) {
      const auto& judgement = updates_[slot.update].judgement;
      if (judgement.outcome == Outcome::rect) {
        appendRect(next_, judgement.record, slot);
      }
    }
    else if (slot.outcome == Outcome::rect) {
      appendRect(next_, list_.rects[slot.rect], slot);
    }
  });
  std::swap(list_, next_);
  return {};
}

Result<DisplayListBuilder::Judgement> DisplayListBuilder::judgeNode(
    const scene::Scene& scene, scene::NodeHandle handle,
    const scene::NodeInfo& info, const scene::Viewport& viewport)
{
  chain_.clear();
  auto top = handle;
  auto parent = info.parent;
  while (parent.has_value()) {
    auto ancestor = scene.info(*parent);
    if (!ancestor) {
      return tl::unexpected(ancestor.error());
    }
    top = *parent;
    parent = ancestor->parent;
    chain_.push_back(std::move(*ancestor));
  }
  if (top != scene.root()) {
    return Judgement{};
  }
  auto inherited =
      Inherited{.opacity = FULL_OPACITY, .clip = surfaceOf(viewport)};
  for (auto position = chain_.size(); position-- > 0;) {
    const auto& ancestor = chain_[position];
    const auto opacity =
        inherited.opacity * ancestor.opacity.value_or(FULL_OPACITY);
    if (!(ancestor.visible && opacity > 0.0F)) {
      return Judgement{};
    }
    inherited = childInherited(inherited, ancestor, opacity);
  }
  return judge(info, inherited);
}

DisplayListBuilder::Judgement
DisplayListBuilder::judge(const scene::NodeInfo& info,
                          const Inherited& inherited)
{
  const auto opacity = inherited.opacity * info.opacity.value_or(FULL_OPACITY);
  auto judgement = Judgement{
      .outcome = Outcome::visited,
      .traversed = info.visible && opacity > 0.0F,
      .opacity = opacity,
      .record = render::RectRecord{},
  };
  if (!judgement.traversed) {
    return judgement;
  }
  if (scene::isEmpty(scene::intersect(info.bounds, inherited.clip))) {
    judgement.outcome = Outcome::culled;
    return judgement;
  }
  if (info.kind == scene::NodeKind::text) {
    judgement.outcome = Outcome::textSkipped;
    return judgement;
  }
  if (info.kind == scene::NodeKind::image) {
    judgement.outcome = Outcome::imageSkipped;
    return judgement;
  }
  if (info.kind == scene::NodeKind::group && !info.fill.has_value() &&
      !info.border.has_value() && !info.corners.has_value()) {
    return judgement;
  }
  judgement.record = recordOf(info, opacity, inherited.clip);
  judgement.outcome = Outcome::rect;
  return judgement;
}

DisplayListBuilder::Slot& DisplayListBuilder::slotAt(std::uint32_t index)
{
  if (index >= slots_.size()) {
    slots_.resize(static_cast<std::size_t>(index) + 1U);
  }
  return slots_[index];
}

void DisplayListBuilder::setOutcome(Slot& slot, Outcome outcome)
{
  tally(slot.outcome, false);
  tally(outcome, true);
  slot.outcome = outcome;
}

void DisplayListBuilder::retire(Slot& slot)
{
  tally(slot.outcome, false);
  slot.outcome = Outcome::absent;
  slot.owner.reset();
  slot.rect = NO_RECT;
}

void DisplayListBuilder::tally(Outcome outcome, bool added)
{
  if (outcome == Outcome::absent) {
    return;
  }
  const auto step = [added](std::size_t& field) {
    if (added) {
      field += 1U;
    }
    else {
      field -= 1U;
    }
  };
  step(counters_.visited);
  switch (outcome) {
    case Outcome::rect:
      step(counters_.rects);
      break;
    case Outcome::culled:
      step(counters_.culled);
      break;
    case Outcome::textSkipped:
      step(counters_.textSkipped);
      break;
    case Outcome::imageSkipped:
      step(counters_.imageSkipped);
      break;
    case Outcome::absent:
    case Outcome::visited:
      break;
  }
}

void DisplayListBuilder::appendRect(render::DisplayList& target,
                                    render::RectRecord record, Slot& slot)
{
  target.rects.push_back(std::move(record));
  target.order.push_back(render::PrimitiveRef{
      .kind = render::PrimitiveKind::rect,
      .index = static_cast<std::uint32_t>(target.rects.size() - 1U),
  });
  slot.rect = static_cast<std::uint32_t>(target.rects.size() - 1U);
}
}
