bool overflows(int a, int b, int* out)
{
  return __builtin_add_overflow(a, b, out);
}
