#include <measure.hxx>

int measure(int width, int height, int depth)
{
  return width + height + depth;
}

void wire()
{
  setMeasure(&measure);
}
