#include "base/memory/slot-map.hxx"
#include "base/memory/spsc-channel.hxx"
#include "property.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <nacar/test/seeded-random.hxx>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
using nacar::memory::SlotHandle;
using nacar::memory::SlotMap;
using nacar::memory::SpscChannel;
using nacar::test_support::checkProperty;
using nacar::test_support::PropertySpec;
using Random = nacar::test::SeededRandom;

constexpr auto CHANNEL_SEED = std::uint64_t{20261501};
constexpr auto SLOT_MAP_SEED = std::uint64_t{20261502};
constexpr auto OPERATIONS = std::size_t{300};

struct ChannelOperation
{
  bool push = false;
  std::uint64_t value = 0;
};

struct ChannelCase
{
  std::size_t capacity = 1;
  std::vector<ChannelOperation> operations;
};

ChannelCase channelCase(Random& random)
{
  auto result = ChannelCase{.capacity = std::size_t{1} << random.below(7),
                            .operations = {}};
  for (auto step = std::size_t{0}; step < OPERATIONS; ++step) {
    result.operations.push_back(
        ChannelOperation{.push = random.below(3) != 0, .value = random.next()});
  }
  return result;
}

std::optional<std::string> checkChannel(const ChannelCase& input)
{
  auto channel =
      SpscChannel<std::unique_ptr<std::uint64_t>>::create(input.capacity);
  if (!channel) {
    return std::string{"create rejected a power-of-two capacity"};
  }
  auto model = std::deque<std::uint64_t>{};
  for (const auto& operation : input.operations) {
    if (operation.push) {
      auto element = std::make_unique<std::uint64_t>(operation.value);
      const auto accepted = (*channel)->tryPush(std::move(element));
      const auto expected = model.size() < input.capacity;
      if (accepted != expected) {
        return std::string{"push accepted "} + std::to_string(accepted) +
               " with " + std::to_string(model.size()) + " queued of " +
               std::to_string(input.capacity);
      }
      if (accepted) {
        model.push_back(operation.value);
      }
      else if (element == nullptr) {
        return std::string{"a refused push consumed its element"};
      }
      continue;
    }
    auto popped = (*channel)->tryPop();
    if (model.empty()) {
      if (popped.has_value()) {
        return std::string{"pop returned an element from an empty channel"};
      }
      continue;
    }
    if (!popped.has_value() || *popped == nullptr ||
        **popped != model.front()) {
      return std::string{
                 "pop returned the wrong element for the model front "} +
             std::to_string(model.front());
    }
    model.pop_front();
  }
  return std::nullopt;
}

struct SlotOperation
{
  enum class Kind : std::uint8_t
  {
    insert,
    erase,
    find
  };
  Kind kind = Kind::insert;
  std::int64_t value = 0;
  std::uint64_t pick = 0;
};

std::vector<SlotOperation> slotOperations(Random& random)
{
  auto operations = std::vector<SlotOperation>{};
  for (auto step = std::size_t{0}; step < OPERATIONS; ++step) {
    const auto roll = random.below(10);
    const auto kind = roll < 4   ? SlotOperation::Kind::insert
                      : roll < 8 ? SlotOperation::Kind::erase
                                 : SlotOperation::Kind::find;
    operations.push_back(SlotOperation{.kind = kind,
                                       .value = random.between(-1000, 1000),
                                       .pick = random.next()});
  }
  return operations;
}

using HandleKey = std::pair<std::uint32_t, std::uint32_t>;

HandleKey keyOf(SlotHandle handle)
{
  return HandleKey{handle.index, handle.generation};
}

std::optional<std::string>
checkSlotMap(const std::vector<SlotOperation>& operations)
{
  auto map = SlotMap<std::int64_t>{};
  auto model = std::map<HandleKey, std::int64_t>{};
  auto issued = std::vector<SlotHandle>{};

  for (const auto& operation : operations) {
    if (operation.kind == SlotOperation::Kind::insert) {
      const auto handle = map.insert(operation.value);
      if (!handle) {
        return std::string{
            "insert failed under the unlimited generation bound"};
      }
      if (model.contains(keyOf(*handle))) {
        return std::string{"insert returned a handle that is still live"};
      }
      model.emplace(keyOf(*handle), operation.value);
      issued.push_back(*handle);
    }
    else if (issued.empty()) {
      continue;
    }
    else {
      const auto handle = issued[operation.pick % issued.size()];
      if (operation.kind == SlotOperation::Kind::erase) {
        const auto erased = map.erase(handle);
        const auto expected = model.erase(keyOf(handle)) == 1;
        if (erased != expected) {
          return std::string{"erase disagreed with the model"};
        }
      }
      else {
        const auto* const found = map.find(handle);
        const auto foundInModel = model.find(keyOf(handle));
        if (foundInModel == model.end()) {
          if (found != nullptr) {
            return std::string{
                "find returned a value for a stale or erased handle"};
          }
        }
        else if (found == nullptr || *found != foundInModel->second) {
          return std::string{"find disagreed with the model"};
        }
      }
    }
    if (map.size() != model.size()) {
      return std::string{"size disagreed with the model: "} +
             std::to_string(map.size()) + " against " +
             std::to_string(model.size());
    }
  }

  auto visited = std::size_t{0};
  auto consistent = true;
  map.forEach(
      [&model, &visited, &consistent](SlotHandle handle, std::int64_t& value) {
        const auto entry = model.find(keyOf(handle));
        if (entry == model.end() || entry->second != value) {
          consistent = false;
        }
        ++visited;
      });
  if (!consistent || visited != model.size()) {
    return std::string{"forEach did not visit exactly the live values"};
  }
  return std::nullopt;
}
}

TEST_CASE("a random push and pop sequence matches a deque model")
{
  checkProperty(PropertySpec{.name = "spsc channel matches deque model",
                             .seed = CHANNEL_SEED,
                             .generate = channelCase,
                             .check = checkChannel});
}

TEST_CASE("a random insert and erase sequence matches a map model")
{
  checkProperty(PropertySpec{.name = "slot map matches map model",
                             .seed = SLOT_MAP_SEED,
                             .generate = slotOperations,
                             .check = checkSlotMap});
}
