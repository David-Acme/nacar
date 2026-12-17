#include <cstddef>

void* operator new(std::size_t size, std::size_t alignment, int extra)
{
  return nullptr;
}
