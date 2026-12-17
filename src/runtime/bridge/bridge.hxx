#pragma once

#include "runtime/vm/machine.hxx"
#include "runtime/vm/program.hxx"
#include "scene/scene.hxx"

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/style.hxx>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace nacar::frame
{
class TextStore;
}

namespace nacar::bridge
{
struct CreateParams
{
  vm::Machine& machine;
  scene::Scene& scene;
  frame::TextStore& text;
  std::uint32_t font = 0;
};

class Bridge
{
public:
  static Result<Bridge> create(const CreateParams& params);

  Result<void> apply(std::span<const std::uint32_t> changedSlots);
  Result<scene::NodeHandle> nodeOf(std::uint32_t element) const;
  std::uint64_t textWrites() const noexcept;

private:
  struct TextState
  {
    std::string text;
    std::int64_t sizeMicro = 0;
    bool written = false;
  };

  explicit Bridge(const CreateParams& params);

  Result<void> index(const vm::Program& program);
  Result<void> build();
  void removeCreated(std::uint32_t upTo);
  Result<void> bindText(std::uint32_t element);
  Result<void> update(std::uint32_t element, std::uint32_t parts);
  Result<void> updateText(std::uint32_t element);
  Result<nacar::Style> styleOf(std::uint32_t element) const;
  Result<nacar::Length> lengthAt(std::uint32_t slot) const;
  bool isExplicit(std::uint32_t element, std::uint32_t local) const;

  vm::Machine* machine_ = nullptr;
  scene::Scene* scene_ = nullptr;
  frame::TextStore* text_ = nullptr;
  std::uint32_t font_ = 0;
  std::uint64_t textWrites_ = 0;
  std::vector<vm::Element> elements_;
  std::vector<std::optional<scene::NodeKind>> kinds_;
  std::vector<scene::NodeHandle> nodes_;
  std::vector<TextState> texts_;
  std::vector<std::uint32_t> partsOfSlot_;
  std::vector<std::uint32_t> ownerOfSlot_;
  std::vector<std::uint32_t> membersStart_;
  std::vector<std::uint32_t> members_;
  std::vector<std::uint32_t> dirty_;
  std::vector<std::uint32_t> dirtyList_;
};
}
