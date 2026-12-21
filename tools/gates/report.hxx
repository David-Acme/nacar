#pragma once

#include <string>

namespace nacar::gates
{
struct Row
{
  std::string metric;
  std::string unit;
  std::string measured;
  std::string budget;
  std::string limit;
  std::string status;
};

void printRow(const Row& row);
std::string loadAverage();
}
