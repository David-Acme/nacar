#pragma once

#include "frame/text-store.hxx"
#include "render/atlas/atlas.hxx"
#include "text/fonts/font-query.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <memory>
#include <string_view>
#include <utility>

namespace nacar::test
{
inline constexpr auto BRIDGE_SANS_FILE =
    std::string_view{"nacar-test-sans.ttf"};

template <typename Files>
std::unique_ptr<frame::TextStore> makeBridgeStore(const Files& files)
{
  auto created = frame::TextStore::create(render::DESKTOP_ATLAS_CONFIG);
  REQUIRE(created.has_value());
  auto store = std::move(created).value();
  for (const auto& file : files) {
    if (file.name == BRIDGE_SANS_FILE) {
      REQUIRE(store->addFont(std::as_bytes(file.bytes), text::fonts::FontFile{})
                  .has_value());
    }
  }
  return store;
}
}
