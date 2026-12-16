#include "compiler/check/check.hxx"
#include "compiler/syntax/parser.hxx"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>

namespace
{
void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

void verifyModel(std::size_t size, const nacar::check::CheckOutput& output)
{
  const auto& model = output.model;
  require(output.diagnostics.size() <= nacar::check::MAX_CHECK_DIAGNOSTICS);
  for (auto index = std::size_t{0}; index < output.diagnostics.size();
       ++index) {
    const auto& diagnostic = output.diagnostics[index];
    require(diagnostic.code != nullptr);
    require(static_cast<std::size_t>(diagnostic.begin) + diagnostic.length <=
            size);
    require(index == 0 ||
            output.diagnostics[index - 1].begin <= diagnostic.begin);
  }
  const auto slots =
      model.elements.empty()
          ? std::size_t{0}
          : model.elements.back().firstSlot + model.elements.back().slotCount;
  require(model.storage.size() == slots);
  for (auto slot = std::size_t{0}; slot < model.storage.size(); ++slot) {
    require(model.storage[slot] <= slot);
  }
  for (auto index = std::uint32_t{0}; index < model.bindings.size(); ++index) {
    const auto& binding = model.bindings[index];
    require(binding.element < model.elements.size());
    require(static_cast<std::size_t>(binding.span.begin) +
                binding.span.length <=
            size);
    if (binding.kind != nacar::check::BindingKind::handler) {
      require(binding.target == nacar::check::OPAQUE_PROPERTY ||
              binding.target < model.elements[binding.element].slotCount);
    }
    const auto dependencies = model.dependenciesOf(index);
    for (auto position = std::size_t{0}; position < dependencies.size();
         ++position) {
      const auto& dependency = dependencies[position];
      require(dependency.element < model.elements.size());
      require(dependency.property == nacar::check::OPAQUE_PROPERTY ||
              dependency.property <
                  model.elements[dependency.element].slotCount);
      require(position == 0 ||
              dependencies[position - 1].element < dependency.element ||
              (dependencies[position - 1].element == dependency.element &&
               dependencies[position - 1].property < dependency.property));
    }
  }
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto source = std::string(data, data + size);
  const auto parsed = nacar::syntax::parse(source);
  if (!parsed.has_value()) {
    return 0;
  }
  auto checked = nacar::check::check(*parsed);
  if (!checked.has_value()) {
    require(checked.error().definition != nullptr);
    require(std::string_view{checked.error().definition->code}.starts_with(
        "check.too-many-"));
    return 0;
  }
  verifyModel(size, *checked);
  return 0;
}
