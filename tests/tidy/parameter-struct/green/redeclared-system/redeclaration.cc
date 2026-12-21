#include <cstddef>
#include <cstring>

extern "C" void* memcpy(void* destination, const void* source,
                        std::size_t count) noexcept;
