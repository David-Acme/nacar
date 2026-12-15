#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string_view>

int main(int argc, char* const* argv)
{
  if (argc != 2) {
    return 2;
  }
  const auto scenario = std::string_view{argv[1]};
  if (scenario == "abort") {
    std::abort();
  }
  if (scenario == "terminate-signal") {
    static_cast<void>(std::raise(SIGTERM));
    return 0;
  }
  if (scenario == "exit-one") {
    return 1;
  }
  if (scenario == "exit-zero" || scenario == "silent" ||
      scenario == "control") {
    return 0;
  }
  if (scenario == "stdout-only") {
    const auto text = std::string_view{"only stdout\n"};
    static_cast<void>(std::fwrite(text.data(), 1, text.size(), stdout));
    return 0;
  }
  if (scenario == "echo-pair") {
    const auto text = std::string_view{"same bytes\n"};
    static_cast<void>(std::fwrite(text.data(), 1, text.size(), stdout));
    static_cast<void>(std::fwrite(text.data(), 1, text.size(), stderr));
    return 0;
  }
  return 2;
}
