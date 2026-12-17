#include <functional>

using Subscriber = std::function<int(int, int, int)>;

void subscribe(Subscriber subscriber) {}

void wireCallback()
{
  subscribe(
      [](int width, int height, int depth) { return width * height * depth; });
}
