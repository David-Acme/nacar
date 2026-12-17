#pragma once

#include "runtime/vm/machine.hxx"
#include "runtime/vm/program.hxx"
#include "scene/scene.hxx"

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/style.hxx>
#include <optional>
#include <span>
#include <vector>

namespace nacar::bridge
{
class Bridge
{
public:
  static Result<Bridge> create(vm::Machine& machine, scene::Scene& scene);

  Result<void> apply(std::span<const std::uint32_t> changedSlots);
  std::optional<scene::NodeHandle> nodeOf(std::uint32_t element) const;

private:
  Bridge(vm::Machine& machine, scene::Scene& scene);

  Result<void> index(const vm::Program& program);
  Result<void> build();
  void removeCreated(std::uint32_t upTo);
  Result<void> update(std::uint32_t element, std::uint8_t parts);
  Result<nacar::Style> styleOf(std::uint32_t element) const;
  Result<nacar::Length> lengthAt(std::uint32_t slot) const;
  bool isExplicit(std::uint32_t element, std::uint32_t local) const;

  vm::Machine* machine_ = nullptr;
  scene::Scene* scene_ = nullptr;
  std::vector<vm::Element> elements_;
  std::vector<scene::NodeKind> kinds_;
  std::vector<scene::NodeHandle> nodes_;
  std::vector<std::uint8_t> partsOfSlot_;
  std::vector<std::uint32_t> ownerOfSlot_;
  std::vector<std::uint32_t> membersStart_;
  std::vector<std::uint32_t> members_;
  std::vector<std::uint8_t> dirty_;
  std::vector<std::uint32_t> dirtyList_;
};
}
