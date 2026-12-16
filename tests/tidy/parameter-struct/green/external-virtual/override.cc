#include <source.hxx>

struct Source final : ExternalSource
{
  int getText(int start, int length, int flags) override
  {
    return start + length + flags;
  }
};
