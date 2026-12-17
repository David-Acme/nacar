#include <nacar/base/log/log.hxx>

void run(const char* userText)
{
  nacar::log::info("typed {}", userText);
}
