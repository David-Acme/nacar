auto my_printf_helper = 1;
auto text = "throw try catch printf new";
auto raw = R"(throw)";
int retry_count = 1;
struct A { A(const A&) = delete; };
void* operator new(unsigned long size);
auto f = [](int x) -> int { return x; };
auto n = static_cast<int>(sizeof(int) * 2);
int g(int) noexcept;
auto c = '/';
auto digits = 1'000;
#include <nacar/base/error/result.hxx>
#ifdef NACAR_X
int enabled = 1;
#else
int enabled = 0;
#endif
#define NACAR_LINE \
  1
