#pragma once

using MeasureFunction = int (*)(int, int, int);
void setMeasure(MeasureFunction measure);
