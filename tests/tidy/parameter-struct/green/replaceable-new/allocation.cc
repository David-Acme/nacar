#include <cstddef>
#include <new>

void* operator new(std::size_t size, std::align_val_t alignment,
                   const std::nothrow_t& tag) noexcept
{
  return nullptr;
}
