#include "render/blend.hxx"
#include "render/display-list.hxx"

#include <catch2/catch_test_macros.hpp>

namespace render = nacar::render;

TEST_CASE("a channel scaled by a coverage rounds half up")
{
  const auto source =
      render::Premultiplied{.red = 7, .green = 7, .blue = 7, .alpha = 255};
  const auto scaled = render::scale(source, 128);
  CHECK(scaled.red == 4);
  CHECK(scaled.alpha == 128);
}

TEST_CASE("premultiplying rounds each channel to the nearest level")
{
  const auto premultiplied = render::premultiply(
      render::Color{.red = 7, .green = 0, .blue = 0, .alpha = 128});
  CHECK(premultiplied.red == 4);
  CHECK(premultiplied.alpha == 128);
}
