#include <measure.hxx>

void wireLambda()
{
  setMeasure(
      [](int width, int height, int depth) { return width * height * depth; });
}
