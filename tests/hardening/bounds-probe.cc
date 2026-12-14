#include <cstddef>
#include <vector>

int main(int argc, char*[])
{
  const auto values = std::vector<int>{1, 2, 3};
  const auto index = static_cast<std::size_t>(argc) * 4;
  return values[index];
}
