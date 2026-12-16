#include "compiler/check/check.hxx"
#include "compiler/syntax/parser.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace
{
nacar::Result<nacar::check::CheckOutput> checkText(std::string_view source)
{
  const auto parsed = nacar::syntax::parse(source);
  REQUIRE(parsed.has_value());
  return nacar::check::check(*parsed);
}
}

TEST_CASE("storage groups and dependency spans are exposed by the model",
          "[compiler-check][model]")
{
  const auto aliased = checkText(R"(export component Binding {
    inout property flag: bool = false
    Toggle {
        id: toggle
        checked <=> root.flag
    }
}
)");
  REQUIRE(aliased.has_value());
  const auto& model = aliased->model;
  CHECK(model.storageOf(1, 6) == 5);
  CHECK(model.storageOf(0, 5) == 5);
  CHECK(model.storageOf(1, 99) == nacar::check::NO_INDEX);
  CHECK(model.storageOf(9, 0) == nacar::check::NO_INDEX);
  CHECK(model.storageOf(0, nacar::check::OPAQUE_PROPERTY) ==
        nacar::check::NO_INDEX);

  const auto sums = checkText(R"(export component Sums {
    in property padding: length = 4dp
    property extra: length = padding + 1dp
    width: height + height + padding
    height: extra + padding
}
)");
  REQUIRE(sums.has_value());
  const auto spans = sums->model.dependenciesOf(2);
  REQUIRE(spans.size() == 2);
  CHECK(spans[0].property == 3);
  CHECK(spans[1].property == 5);
  CHECK(sums->model.dependenciesOf(3).size() == 2);
}
