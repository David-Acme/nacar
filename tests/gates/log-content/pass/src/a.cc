#include <nacar/base/log/log.hxx>

void run(int count)
{
  nacar::log::info("db opened in {} ms", count);
  nacar::log::debug("text {}", count);
}
