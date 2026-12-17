using MeasureFunction = int (*)(int, int, int);

void setMeasure(MeasureFunction measure) {}

void wireLambda()
{
  setMeasure(
      [](int width, int height, int depth) { return width * height * depth; });
}
