#include "platform-move.hxx"

#include "platform/platform.hxx"

#include <utility>

namespace nacar::platform::test
{
Platform moveOutOf(Platform& source)
{
  return std::move(source);
}
}
