#include "compiler/check/check.hxx"
#include "compiler/emit/emit.hxx"
#include "compiler/syntax/parser.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/loader.hxx"
#include "runtime/vm/machine.hxx"
#include "runtime/vm/program.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <string_view>

namespace
{
using nacar::vm::Machine;

constexpr std::int64_t MICRO_DP = 1000000;
constexpr std::uint32_t X_LOCAL = 0;
constexpr std::uint32_t WIDTH_LOCAL = 2;
constexpr std::uint32_t HEIGHT_LOCAL = 3;
constexpr std::uint32_t WIDTH_BIT = 1U << WIDTH_LOCAL;
constexpr std::uint32_t HEIGHT_BIT = 1U << HEIGHT_LOCAL;
constexpr std::uint32_t X_BIT = 1U << X_LOCAL;
constexpr std::uint32_t ITEM_COUNT = 5;

nacar::Result<std::unique_ptr<Machine>> loadText(std::string_view source)
{
  const auto parsed = nacar::syntax::parse(source);
  REQUIRE(parsed.has_value());
  const auto checked = nacar::check::check(*parsed);
  REQUIRE(checked.has_value());
  const auto emitted = nacar::emit::emitProgram(*parsed, *checked);
  REQUIRE(emitted.has_value());
  const auto bytes = nacar::vm::encodeBlob(*emitted);
  REQUIRE(bytes.has_value());
  return nacar::vm::loadBlob(*bytes);
}

std::uint32_t slotOf(const Machine& machine, std::uint32_t element,
                     std::uint32_t local)
{
  return machine.program().elements[element].firstSlot + local;
}

std::int64_t lengthOf(const Machine& machine, std::uint32_t element,
                      std::uint32_t local)
{
  const auto value = machine.number(slotOf(machine, element, local));
  REQUIRE(value.has_value());
  return *value;
}
}

TEST_CASE("a root binding of a component reaches every instance of it",
          "[compiler-emit][instance]")
{
  auto machine = loadText(R"(component Card {
    width: 10dp
    height: 4dp
    Rect {
        inset: 0
    }
}

export component Main {
    Card {
    }
}
)");
  REQUIRE(machine.has_value());
  REQUIRE((*machine)->program().elements.size() == 5);
  CHECK(lengthOf(**machine, 3, WIDTH_LOCAL) == 10 * MICRO_DP);
  CHECK(lengthOf(**machine, 3, HEIGHT_LOCAL) == 4 * MICRO_DP);
  CHECK((*machine)->program().elements[3].explicitMask ==
        (WIDTH_BIT | HEIGHT_BIT));
}

TEST_CASE("an instance's own binding overrides the declaration for the same "
          "property and keeps the others",
          "[compiler-emit][instance]")
{
  auto machine = loadText(R"(component Card {
    width: 10dp
    height: 4dp
    Rect {
        inset: 0
    }
}

export component Main {
    Card {
        width: 3dp
    }
}
)");
  REQUIRE(machine.has_value());
  REQUIRE((*machine)->program().elements.size() == 5);
  CHECK(lengthOf(**machine, 3, WIDTH_LOCAL) == 3 * MICRO_DP);
  CHECK(lengthOf(**machine, 3, HEIGHT_LOCAL) == 4 * MICRO_DP);
  CHECK((*machine)->program().elements[3].explicitMask ==
        (WIDTH_BIT | HEIGHT_BIT));
}

TEST_CASE("a property bound at neither the declaration nor the instance keeps "
          "the catalog default and sets no mask bit",
          "[compiler-emit][instance]")
{
  auto machine = loadText(R"(component Card {
    height: 4dp
    Rect {
        inset: 0
    }
}

export component Main {
    Card {
    }
}
)");
  REQUIRE(machine.has_value());
  REQUIRE((*machine)->program().elements.size() == 5);
  CHECK(lengthOf(**machine, 3, WIDTH_LOCAL) == 0);
  CHECK(lengthOf(**machine, 3, HEIGHT_LOCAL) == 4 * MICRO_DP);
  CHECK((*machine)->program().elements[3].explicitMask == HEIGHT_BIT);
}

TEST_CASE("a declaration's geometry reaches an instance nested in another "
          "instance, and the outer instance overrides its own declaration",
          "[compiler-emit][instance]")
{
  auto machine = loadText(R"(component Inner {
    width: 6dp
    Rect {
        inset: 0
    }
}

component Outer {
    height: 9dp
    Inner {
    }
}

export component Main {
    Outer {
        height: 2dp
    }
}
)");
  REQUIRE(machine.has_value());
  REQUIRE((*machine)->program().elements.size() == 9);
  CHECK(lengthOf(**machine, 3, WIDTH_LOCAL) == 6 * MICRO_DP);
  CHECK(lengthOf(**machine, 6, HEIGHT_LOCAL) == 2 * MICRO_DP);
  CHECK((*machine)->program().elements[6].explicitMask == HEIGHT_BIT);
  CHECK(lengthOf(**machine, 7, WIDTH_LOCAL) == 6 * MICRO_DP);
  CHECK((*machine)->program().elements[7].explicitMask == WIDTH_BIT);
}

TEST_CASE("a declaration that reads its component's property follows the "
          "instance's property, which the host writes",
          "[compiler-emit][instance]")
{
  auto machine = loadText(R"(component Card {
    in property size: length
    width: size + 1dp
    height: 4dp
    Rect {
        inset: 0
    }
}

export component Main {
    Card {
    }
}
)");
  REQUIRE(machine.has_value());
  const auto sizeSlot = slotOf(**machine, 3, ITEM_COUNT);
  REQUIRE((*machine)->begin().has_value());
  REQUIRE((*machine)->writeLength(sizeSlot, 3 * MICRO_DP).has_value());
  REQUIRE((*machine)->commit().has_value());
  CHECK(lengthOf(**machine, 3, WIDTH_LOCAL) == 4 * MICRO_DP);
}

TEST_CASE("an instance's own value feeds the declaration that reads its "
          "property",
          "[compiler-emit][instance]")
{
  auto machine = loadText(R"(component Card {
    in property size: length
    width: size + 1dp
    Rect {
        inset: 0
    }
}

export component Main {
    Card {
        size: 5dp
    }
}
)");
  REQUIRE(machine.has_value());
  CHECK(lengthOf(**machine, 3, WIDTH_LOCAL) == 6 * MICRO_DP);
}

TEST_CASE("a declared property's initializer reaches each instance",
          "[compiler-emit][instance]")
{
  auto machine = loadText(R"(component Badge {
    in property label: length = 3dp
    Rect {
        width: label
    }
}

export component Main {
    Badge {
    }
}
)");
  REQUIRE(machine.has_value());
  REQUIRE((*machine)->program().elements.size() == 5);
  CHECK(lengthOf(**machine, 3, ITEM_COUNT) == 3 * MICRO_DP);
  CHECK(lengthOf(**machine, 4, WIDTH_LOCAL) == 3 * MICRO_DP);
}

TEST_CASE("an instance's value replaces a declared property's initializer",
          "[compiler-emit][instance]")
{
  auto machine = loadText(R"(component Badge {
    in property label: length = 3dp
    Rect {
        width: label
    }
}

export component Main {
    Badge {
        label: 9dp
    }
}
)");
  REQUIRE(machine.has_value());
  CHECK(lengthOf(**machine, 3, ITEM_COUNT) == 9 * MICRO_DP);
  CHECK(lengthOf(**machine, 4, WIDTH_LOCAL) == 9 * MICRO_DP);
}

TEST_CASE("an instance's conditional binding replaces the declaration, and "
          "its false condition gives the zero default as a when block does",
          "[compiler-emit][instance]")
{
  SECTION("the condition is false")
  {
    auto machine = loadText(R"(component Card {
    in property on: bool
    width: 10dp
    Rect {
        inset: 0
    }
}

export component Main {
    Card {
        on: false
        when (on) {
            width: 3dp
        }
    }
}
)");
    REQUIRE(machine.has_value());
    CHECK(lengthOf(**machine, 3, WIDTH_LOCAL) == 0);
  }
  SECTION("the condition is true")
  {
    auto machine = loadText(R"(component Card {
    in property on: bool
    width: 10dp
    Rect {
        inset: 0
    }
}

export component Main {
    Card {
        on: true
        when (on) {
            width: 3dp
        }
    }
}
)");
    REQUIRE(machine.has_value());
    CHECK(lengthOf(**machine, 3, WIDTH_LOCAL) == 3 * MICRO_DP);
  }
}

TEST_CASE("a declared geometry binding makes the instance's x explicit for "
          "placement",
          "[compiler-emit][instance]")
{
  auto machine = loadText(R"(component Card {
    x: 4dp
    Rect {
        inset: 0
    }
}

export component Main {
    Card {
    }
}
)");
  REQUIRE(machine.has_value());
  CHECK(lengthOf(**machine, 3, X_LOCAL) == 4 * MICRO_DP);
  CHECK((*machine)->program().elements[3].explicitMask == X_BIT);
}
