#include "compiler/check/check-errors.hxx"
#include "compiler/check/check.hxx"
#include "compiler/syntax/parser.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>

namespace
{
using nacar::check::CheckOutput;
using nacar::check::MAX_CHECK_BINDINGS;
using nacar::check::MAX_CHECK_COMPONENTS;
using nacar::check::MAX_CHECK_DIAGNOSTICS;
using nacar::check::MAX_CHECK_ELEMENTS;

nacar::Result<CheckOutput> checkText(const std::string& source)
{
  const auto parsed = nacar::syntax::parse(source);
  REQUIRE(parsed.has_value());
  return nacar::check::check(*parsed);
}

std::string repeated(std::string_view piece, std::uint32_t count)
{
  auto text = std::string{};
  text.reserve(piece.size() * count);
  for (auto index = std::uint32_t{0}; index < count; ++index) {
    text += piece;
  }
  return text;
}

std::string nestedWhenSource(std::uint32_t rects)
{
  constexpr auto LEVELS = std::uint32_t{60};
  constexpr auto READS_PER_LEVEL = std::uint32_t{12};
  auto source = std::string{"export component Gate {\n"};
  for (auto index = std::uint32_t{0}; index < LEVELS * READS_PER_LEVEL;
       ++index) {
    source += "    in property p" + std::to_string(index) + ": bool\n";
  }
  for (auto level = std::uint32_t{0}; level < LEVELS; ++level) {
    auto condition = std::string{};
    for (auto read = std::uint32_t{0}; read < READS_PER_LEVEL; ++read) {
      condition += (read == 0 ? "" : " && ") + std::string{"p"} +
                   std::to_string(level * READS_PER_LEVEL + read);
    }
    source += "when " + condition + " {\n";
  }
  source += repeated("Rect {\nwidth: 1dp\nheight: 1dp\nx: 1dp\ny: 1dp\n"
                     "inset: 1dp\nradius: 1dp\n}\n",
                     rects);
  source += repeated("}\n", LEVELS);
  return source + "}\n";
}
}

TEST_CASE("elements stop exactly at MAX_CHECK_ELEMENTS",
          "[compiler-check][limits]")
{
  const auto fits = "export component Many {\n" +
                    repeated("    Rect {}\n", MAX_CHECK_ELEMENTS - 1U) + "}\n";
  const auto accepted = checkText(fits);
  REQUIRE(accepted.has_value());
  CHECK(accepted->model.elements.size() == MAX_CHECK_ELEMENTS);

  const auto tooMany = "export component Many {\n" +
                       repeated("    Rect {}\n", MAX_CHECK_ELEMENTS) + "}\n";
  const auto rejected = checkText(tooMany);
  REQUIRE_FALSE(rejected.has_value());
  CHECK(nacar::is(rejected.error(), nacar::check_errors::TOO_MANY_ELEMENTS));
}

TEST_CASE("bindings stop exactly at MAX_CHECK_BINDINGS",
          "[compiler-check][limits]")
{
  const auto bindings =
      std::string{"    width: 1dp\n    height: 1dp\n    x: 1dp\n"
                  "    y: 1dp\n"};
  const auto child = "    Rect {\n    width: 1dp\n    height: 1dp\n"
                     "    x: 1dp\n    y: 1dp\n    }\n";
  const auto fits = "export component Many {\n" + bindings +
                    repeated(child, MAX_CHECK_ELEMENTS - 1U) + "}\n";
  const auto accepted = checkText(fits);
  REQUIRE(accepted.has_value());
  CHECK(accepted->model.bindings.size() == MAX_CHECK_BINDINGS);

  const auto tooMany = "export component Many {\n" + bindings +
                       "    inset: 1dp\n" +
                       repeated(child, MAX_CHECK_ELEMENTS - 1U) + "}\n";
  const auto rejected = checkText(tooMany);
  REQUIRE_FALSE(rejected.has_value());
  CHECK(nacar::is(rejected.error(), nacar::check_errors::TOO_MANY_BINDINGS));
}

TEST_CASE("dependencies stop at MAX_CHECK_DEPENDENCIES",
          "[compiler-check][limits]")
{
  constexpr auto DEPENDENCIES_PER_BINDING = std::uint32_t{60 * 12};
  constexpr auto FITS_RECTS = std::uint32_t{242};
  const auto accepted = checkText(nestedWhenSource(FITS_RECTS));
  REQUIRE(accepted.has_value());
  CHECK(accepted->model.dependencyList.size() ==
        std::size_t{FITS_RECTS} * 6U * DEPENDENCIES_PER_BINDING);

  const auto rejected = checkText(nestedWhenSource(FITS_RECTS + 1U));
  REQUIRE_FALSE(rejected.has_value());
  CHECK(
      nacar::is(rejected.error(), nacar::check_errors::TOO_MANY_DEPENDENCIES));
}

TEST_CASE("components stop exactly at MAX_CHECK_COMPONENTS",
          "[compiler-check][limits]")
{
  auto fits = std::string{};
  for (auto index = std::uint32_t{0}; index < MAX_CHECK_COMPONENTS; ++index) {
    fits += "component C" + std::to_string(index) + " {}\n";
  }
  const auto accepted = checkText(fits);
  REQUIRE(accepted.has_value());
  CHECK(accepted->model.components.size() == MAX_CHECK_COMPONENTS);

  const auto rejected = checkText(fits + "component Extra {}\n");
  REQUIRE_FALSE(rejected.has_value());
  CHECK(nacar::is(rejected.error(), nacar::check_errors::TOO_MANY_COMPONENTS));
}

TEST_CASE("element slots stop at MAX_CHECK_SLOTS", "[compiler-check][limits]")
{
  auto wide = std::string{"component Wide {\n"};
  for (auto index = std::uint32_t{0}; index < 200; ++index) {
    wide += "    in property p" + std::to_string(index) + ": length\n";
  }
  wide += "}\n";
  const auto fits = wide + "export component Host {\n" +
                    repeated("    Wide {}\n", 5100) + "}\n";
  const auto accepted = checkText(fits);
  REQUIRE(accepted.has_value());

  const auto rejected = checkText(wide + "export component Host {\n" +
                                  repeated("    Wide {}\n", 5200) + "}\n");
  REQUIRE_FALSE(rejected.has_value());
  CHECK(nacar::is(rejected.error(), nacar::check_errors::TOO_MANY_SLOTS));
}

TEST_CASE("diagnostics are sorted and capped at MAX_CHECK_DIAGNOSTICS",
          "[compiler-check][limits]")
{
  const auto source = "export component Many {\n" +
                      repeated("    Gizmo {}\n", MAX_CHECK_DIAGNOSTICS + 50) +
                      "}\n";
  const auto checked = checkText(source);
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == MAX_CHECK_DIAGNOSTICS);
  for (auto index = std::size_t{1}; index < checked->diagnostics.size();
       ++index) {
    CHECK(checked->diagnostics[index - 1].begin <=
          checked->diagnostics[index].begin);
  }
  CHECK(checked->diagnostics.front().begin == 28);
  CHECK(checked->diagnostics.front().code->code ==
        "check.unknown-element-type");
}
