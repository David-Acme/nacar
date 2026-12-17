#include "layout/yoga-style.hxx"

#include <nacar/layout/style.hxx>
#include <string_view>
#include <yoga/YGEnums.h>
#include <yoga/YGNode.h>
#include <yoga/YGNodeStyle.h>

namespace
{
void readMapped()
{
  const auto node = YGNodeNew();
  nacar::layout_detail::applyStyle(node, nacar::Style{});
  nacar::layout_detail::readStyle(node, nacar::layout_detail::GapUnits{});
  YGNodeFree(node);
}

void readUnmappedDisplay()
{
  const auto node = YGNodeNew();
  YGNodeStyleSetDisplay(node, YGDisplayContents);
  nacar::layout_detail::readStyle(node, nacar::layout_detail::GapUnits{});
}

void readUnmappedPositionType()
{
  const auto node = YGNodeNew();
  YGNodeStyleSetPositionType(node, YGPositionTypeStatic);
  nacar::layout_detail::readStyle(node, nacar::layout_detail::GapUnits{});
}
}

int main(int argc, char* const* argv)
{
  if (argc != 2) {
    return 2;
  }
  const auto scenario = std::string_view{argv[1]};
  if (scenario == "control") {
    readMapped();
    return 0;
  }
  if (scenario == "unmapped-display") {
    readUnmappedDisplay();
    return 0;
  }
  if (scenario == "unmapped-position-type") {
    readUnmappedPositionType();
    return 0;
  }
  return 2;
}
