#include "app/frame-snapshot.hxx"
#include "base/memory/arena.hxx"
#include "render/display-list.hxx"
#include "render/render-errors.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace
{
using nacar::app::SnapshotDesc;
using nacar::app::snapshotInto;
using nacar::memory::Arena;
using nacar::render::DisplayList;
using nacar::render::MaskRecord;

constexpr auto PLOT_STRIDE = std::size_t{8};
constexpr auto MASK_WIDTH = std::uint32_t{3};
constexpr auto MASK_HEIGHT = std::uint32_t{2};

constexpr auto PLOT =
    std::array<std::uint8_t, 2 * PLOT_STRIDE>{1, 2, 3, 90, 91, 92, 93, 94,
                                              4, 5, 6, 95, 96, 97, 98, 99};

DisplayList listWith(MaskRecord mask)
{
  auto list = DisplayList{};
  list.masks.push_back(mask);
  return list;
}
}

TEST_CASE("a snapshot copies each mask row by row, without the plot's "
          "stride padding",
          "[app][snapshot]")
{
  auto arena = Arena{};
  const auto list = listWith(MaskRecord{
      .width = MASK_WIDTH,
      .height = MASK_HEIGHT,
      .stride = PLOT_STRIDE,
      .alpha = std::span<const std::uint8_t>{PLOT}.first(
          (MASK_HEIGHT - 1U) * PLOT_STRIDE + MASK_WIDTH),
      .color = {},
      .clip = {},
  });

  const auto packet = snapshotInto(SnapshotDesc{
      .arena = arena,
      .list = list,
      .repaint = {},
      .width = 4,
      .height = 4,
  });

  REQUIRE(packet.has_value());
  REQUIRE(packet->masks.size() == 1U);
  const auto& copy = packet->masks.front();
  CHECK(copy.stride == MASK_WIDTH);
  CHECK(std::vector<std::uint8_t>(copy.alpha.begin(), copy.alpha.end()) ==
        std::vector<std::uint8_t>{1, 2, 3, 4, 5, 6});
  CHECK(copy.alpha.data() != PLOT.data());
}

TEST_CASE("a snapshot rejects a mask whose pixels stop before its last row",
          "[app][snapshot]")
{
  auto arena = Arena{};
  const auto list = listWith(MaskRecord{
      .width = MASK_WIDTH,
      .height = MASK_HEIGHT,
      .stride = PLOT_STRIDE,
      .alpha = std::span<const std::uint8_t>{PLOT}.first(
          (MASK_HEIGHT - 1U) * PLOT_STRIDE + MASK_WIDTH - 1U),
      .color = {},
      .clip = {},
  });

  const auto packet = snapshotInto(SnapshotDesc{
      .arena = arena,
      .list = list,
      .repaint = {},
      .width = 4,
      .height = 4,
  });

  REQUIRE_FALSE(packet.has_value());
  CHECK(packet.error().definition == &nacar::render_errors::INVALID_MASK);
}

TEST_CASE("a snapshot rejects a mask whose stride is narrower than its width",
          "[app][snapshot]")
{
  auto arena = Arena{};
  const auto list = listWith(MaskRecord{
      .width = MASK_WIDTH,
      .height = MASK_HEIGHT,
      .stride = MASK_WIDTH - 1U,
      .alpha = std::span<const std::uint8_t>{PLOT},
      .color = {},
      .clip = {},
  });

  const auto packet = snapshotInto(SnapshotDesc{
      .arena = arena,
      .list = list,
      .repaint = {},
      .width = 4,
      .height = 4,
  });

  REQUIRE_FALSE(packet.has_value());
  CHECK(packet.error().definition == &nacar::render_errors::INVALID_MASK);
}
