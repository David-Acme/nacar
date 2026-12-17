#include <subscriber.hxx>

void wireCallback()
{
  subscribe(
      [](int width, int height, int depth) { return width * height * depth; });
}
