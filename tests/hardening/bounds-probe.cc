#include <array>
#include <cstddef>
#include <cstring>
#include <vector>

int main(int argc, char*[])
{
  const auto source = std::array<char, 2>{'x', '\0'};
  auto buffer = std::array<char, 16>{};
  const auto copied = static_cast<std::size_t>(argc);
  std::memcpy(buffer.data(), source.data(), copied);
  const auto values = std::vector<int>{1, 2, 3};
  const auto index = static_cast<std::size_t>(argc) * 4;
  return values[index] + buffer[0];
}
