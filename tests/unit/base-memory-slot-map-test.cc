#include "base/memory/memory-errors.hxx"
#include "base/memory/slot-map.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <vector>

namespace
{
using nacar::is;
using nacar::memory::NULL_INDEX;
using nacar::memory::SlotHandle;
using nacar::memory::SlotMap;
using nacar::memory_errors::SLOT_MAP_FULL;

static_assert(sizeof(SlotHandle) == 8);
static_assert(sizeof(SlotHandle::index) == 4);
static_assert(sizeof(SlotHandle::generation) == 4);

template <typename Map>
SlotHandle insertOrFail(Map& map, int value)
{
  const auto handle = map.insert(value);
  REQUIRE(handle.has_value());
  return *handle;
}
}

TEST_CASE(
    "a slot handle is eight bytes with a 32-bit index and a 32-bit generation")
{
  CHECK(sizeof(SlotHandle) == 8);
  CHECK(SlotMap<int>::overheadPerSlot() == 12);
  CHECK(SlotMap<std::uint64_t>::overheadPerSlot() == 16);
}

TEST_CASE("an inserted value is found through its handle")
{
  auto map = SlotMap<int>{};

  const auto handle = insertOrFail(map, 42);

  REQUIRE(map.find(handle) != nullptr);
  CHECK(*map.find(handle) == 42);
  CHECK(map.size() == 1);
}

TEST_CASE("find through a const map returns the value")
{
  auto map = SlotMap<int>{};
  const auto handle = insertOrFail(map, 5);
  const auto& view = map;

  REQUIRE(view.find(handle) != nullptr);
  CHECK(*view.find(handle) == 5);
  CHECK(view.find(SlotHandle{}) == nullptr);
}

TEST_CASE("an erased handle no longer finds its value and erases only once")
{
  auto map = SlotMap<int>{};
  const auto handle = insertOrFail(map, 1);

  CHECK(map.erase(handle));

  CHECK(map.find(handle) == nullptr);
  CHECK(!(map.erase(handle)));
  CHECK(map.size() == 0);
}

TEST_CASE("a stale handle never reaches a new occupant of the same index")
{
  auto map = SlotMap<int>{};
  const auto oldHandle = insertOrFail(map, 1);
  REQUIRE(map.erase(oldHandle));

  const auto newHandle = insertOrFail(map, 2);

  CHECK(newHandle.index == oldHandle.index);
  CHECK(newHandle.generation != oldHandle.generation);
  CHECK(map.find(oldHandle) == nullptr);
  CHECK(!(map.erase(oldHandle)));
  REQUIRE(map.find(newHandle) != nullptr);
  CHECK(*map.find(newHandle) == 2);
}

TEST_CASE(
    "a handle whose index is out of range finds nothing and erases nothing")
{
  auto map = SlotMap<int>{};
  insertOrFail(map, 3);

  CHECK(map.find(SlotHandle{.index = 7, .generation = 1}) == nullptr);
  CHECK(!(map.erase(SlotHandle{.index = 7, .generation = 1})));
  CHECK(map.find(SlotHandle{}) == nullptr);
  CHECK(!(map.erase(SlotHandle{})));
  CHECK(map.size() == 1);
}

TEST_CASE("a full map rejects an insert with memory.slot-map-full and keeps "
          "its values")
{
  auto map = SlotMap<int>{2};
  const auto first = insertOrFail(map, 10);
  const auto second = insertOrFail(map, 20);

  const auto rejected = map.insert(30);

  REQUIRE(!(rejected.has_value()));
  CHECK(is(rejected.error(), SLOT_MAP_FULL));
  REQUIRE(map.find(first) != nullptr);
  REQUIRE(map.find(second) != nullptr);
  CHECK(*map.find(first) == 10);
  CHECK(*map.find(second) == 20);
  CHECK(map.size() == 2);
}

TEST_CASE("an erase frees an index for the next insert of a full map")
{
  auto map = SlotMap<int>{1};
  const auto handle = insertOrFail(map, 1);
  REQUIRE(map.erase(handle));

  const auto reused = map.insert(2);

  REQUIRE(reused.has_value());
  CHECK(reused->index == handle.index);
}

TEST_CASE("erasing two values frees two indices for two inserts of a full map")
{
  auto map = SlotMap<int>{2};
  const auto first = insertOrFail(map, 1);
  const auto second = insertOrFail(map, 2);
  REQUIRE(map.erase(first));
  REQUIRE(map.erase(second));

  const auto reusedFirst = map.insert(3);
  const auto reusedSecond = map.insert(4);

  REQUIRE(reusedFirst.has_value());
  REQUIRE(reusedSecond.has_value());
  CHECK(map.size() == 2);
}

TEST_CASE("a map with a limit above the index space still inserts")
{
  auto map = SlotMap<int>{static_cast<std::size_t>(NULL_INDEX) + 5};

  const auto handle = insertOrFail(map, 8);

  CHECK(handle.index != NULL_INDEX);
  CHECK(*map.find(handle) == 8);
}

TEST_CASE(
    "an erased slot whose generation reached the limit is retired, not reused")
{
  auto map = SlotMap<int, 3>{};
  auto handle = insertOrFail(map, 1);
  REQUIRE(map.erase(handle));
  handle = insertOrFail(map, 2);
  REQUIRE(map.erase(handle));
  handle = insertOrFail(map, 3);
  REQUIRE(handle.generation == 3);
  const auto last = handle;

  CHECK(map.erase(last));

  CHECK(map.find(last) == nullptr);
  CHECK(!(map.erase(last)));
  const auto next = insertOrFail(map, 4);
  CHECK(next.index != last.index);
  CHECK(next.generation == 1);
  CHECK(*map.find(next) == 4);
}

TEST_CASE("forEach visits each live value once with its handle")
{
  auto map = SlotMap<int>{};
  const auto first = insertOrFail(map, 1);
  const auto middle = insertOrFail(map, 2);
  insertOrFail(map, 3);
  REQUIRE(map.erase(middle));

  auto seen = std::vector<int>{};
  auto handles = std::vector<SlotHandle>{};
  map.forEach([&seen, &handles](SlotHandle handle, int& value) {
    seen.push_back(value);
    handles.push_back(handle);
    value += 10;
  });

  CHECK(seen == std::vector<int>{1, 3});
  REQUIRE(handles.size() == 2);
  CHECK(handles.front() == first);
  CHECK(*map.find(first) == 11);
}

TEST_CASE("forEach through a const map sees the stored values")
{
  auto map = SlotMap<std::string>{};
  REQUIRE(map.insert(std::string{"alpha"}).has_value());
  REQUIRE(map.insert(std::string{"beta"}).has_value());
  const auto& view = map;

  auto total = std::size_t{0};
  view.forEach([&total](SlotHandle, const std::string& value) {
    total += value.size();
  });

  CHECK(total == 9);
}

TEST_CASE("an empty map visits nothing and has no live values")
{
  auto map = SlotMap<int>{};
  auto visits = 0;

  map.forEach([&visits](SlotHandle, int&) { ++visits; });

  CHECK(visits == 0);
  CHECK(map.size() == 0);
}

TEST_CASE("a stale handle through a const map finds nothing")
{
  auto map = SlotMap<int>{};
  const auto handle = insertOrFail(map, 5);
  REQUIRE(map.erase(handle));

  const auto& view = map;
  CHECK(view.find(handle) == nullptr);
}
