using MeasureFunction = int (*)(int, int, int);

void setMeasure(MeasureFunction measure) {}

int measure(int width, int height, int depth)
{
  return width + height + depth;
}

void wire()
{
  setMeasure(&measure);
}
