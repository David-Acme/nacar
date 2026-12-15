#include <nacar/base/async/manual-executor.hxx>
#include <nacar/base/async/task-scope.hxx>
#include <nacar/base/async/task.hxx>
#include <nacar/test/run.hxx>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
struct Counter
{
  int constructed = 0;
  int destroyed = 0;
};

class Probe final
{
public:
  explicit Probe(Counter& counter) : counter_{&counter}
  {
    ++counter_->constructed;
  }

  Probe(Probe&& other) noexcept
      : counter_{std::exchange(other.counter_, nullptr)}
  {
  }

  Probe(const Probe&) = delete;
  Probe& operator=(const Probe&) = delete;
  Probe& operator=(Probe&&) = delete;

  ~Probe()
  {
    if (counter_ != nullptr) {
      ++counter_->destroyed;
    }
  }

private:
  Counter* counter_;
};

nacar::Task<void> holdsProbe([[maybe_unused]] Probe probe)
{
  co_return;
}

nacar::Task<void> escapingVoid()
{
  const auto element = std::vector<int>{}.at(0);
  static_cast<void>(element);
  co_return;
}

nacar::Task<int> escapingValue()
{
  co_return std::vector<int>{}.at(0);
}

void destroyActiveScope()
{
  auto counter = Counter{};
  auto executor = nacar::ManualExecutor{};
  auto scope = nacar::TaskScope{};
  scope.spawn(executor, holdsProbe(Probe{counter}));
}
}

int main(int argc, char* const* argv)
{
  if (argc != 2) {
    return 2;
  }
  const auto scenario = std::string_view{argv[1]};
  if (scenario == "control") {
    return 0;
  }
  if (scenario == "escape-void") {
    nacar::test::run(escapingVoid());
    return 0;
  }
  if (scenario == "escape-value") {
    static_cast<void>(nacar::test::run(escapingValue()));
    return 0;
  }
  if (scenario == "destroy-active-scope") {
    destroyActiveScope();
    return 0;
  }
  return 2;
}
