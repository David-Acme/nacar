#pragma once

#include "frame/text-store.hxx"
#include "render/display-list.hxx"
#include "scene/geometry.hxx"
#include "scene/scene.hxx"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <optional>
#include <vector>

namespace nacar::frame
{
struct BuildCounters
{
  std::size_t visited = 0;
  std::size_t rects = 0;
  std::size_t culled = 0;
  std::size_t text = 0;
  std::size_t textSkipped = 0;
  std::size_t imageSkipped = 0;
};

struct Inherited
{
  float opacity = 1.0F;
  Frame clip{};
};

class DisplayListBuilder final
{
public:
  explicit DisplayListBuilder(TextStore* text = nullptr);
  Result<void> build(scene::Scene& scene, const scene::Viewport& viewport);
  const render::DisplayList& list() const;
  const BuildCounters& counters() const;

private:
  static constexpr auto NO_RECT = std::numeric_limits<std::uint32_t>::max();

  enum class Outcome : std::uint8_t
  {
    absent,
    visited,
    culled,
    text,
    textSkipped,
    imageSkipped,
    rect,
  };

  struct Slot
  {
    std::optional<scene::NodeHandle> owner;
    std::uint32_t rect = NO_RECT;
    std::uint32_t mask = NO_RECT;
    std::uint32_t maskCount = 0;
    Outcome outcome = Outcome::absent;
    std::uint32_t update = 0;
    std::uint64_t stamp = 0;
  };

  struct Judgement
  {
    Outcome outcome = Outcome::absent;
    bool traversed = false;
    float opacity = 1.0F;
    render::RectRecord record{};
    std::uint32_t maskBegin = 0;
    std::uint32_t maskCount = 0;
  };

  struct Update
  {
    scene::NodeHandle handle{};
    bool alive = false;
    Judgement judgement{};
  };

  Result<void> rebuild(const scene::Scene& scene,
                       const scene::Viewport& viewport);
  Result<void> refresh(const scene::Scene& scene,
                       const scene::Viewport& viewport);
  Result<void> merge(const scene::Scene& scene);
  struct JudgeRequest
  {
    const scene::NodeInfo& info;
    const Inherited& inherited;
    std::vector<render::MaskRecord>& masks;
  };
  struct RectAppend
  {
    render::DisplayList& target;
    render::RectRecord record;
    Slot& slot;
  };
  struct MaskAttach
  {
    render::DisplayList& target;
    std::uint32_t begin;
    std::uint32_t count;
    Slot& slot;
  };
  struct MaskAppend
  {
    render::DisplayList& target;
    const std::vector<render::MaskRecord>& source;
    std::uint32_t begin;
    std::uint32_t count;
    Slot& slot;
  };
  Result<Judgement> judgeNode(const scene::Scene& scene,
                              scene::NodeHandle handle,
                              const scene::NodeInfo& info,
                              const scene::Viewport& viewport);
  Result<Judgement> judge(const JudgeRequest& request);
  std::uint64_t evictionCount() const;
  Slot& slotAt(std::uint32_t index);
  void setOutcome(Slot& slot, Outcome outcome);
  void retire(Slot& slot);
  void tally(Outcome outcome, bool added);
  void appendRect(const RectAppend& request);
  void attachMasks(const MaskAttach& request);
  void appendMasks(const MaskAppend& request);

  render::DisplayList list_;
  render::DisplayList next_;
  BuildCounters counters_;
  std::vector<Slot> slots_;
  std::vector<Update> updates_;
  std::vector<render::MaskRecord> pending_;
  std::vector<scene::NodeInfo> chain_;
  std::vector<Inherited> ancestors_;
  scene::DisplayChanges changes_;
  const scene::Scene* tracked_ = nullptr;
  scene::Viewport viewport_{};
  TextStore* text_ = nullptr;
  std::uint64_t evictions_ = 0;
  std::uint64_t epoch_ = 0;
  bool built_ = false;
};
}
