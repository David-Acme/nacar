#pragma once

#include "runtime/reactive/graph.hxx"
#include "runtime/vm/program.hxx"
#include "runtime/vm/slot-store.hxx"

#include <cstdint>
#include <string>
#include <vector>

namespace nacar::vm
{
class Interpreter final : public reactive::Evaluator
{
public:
  Interpreter(const Program& program, SlotStore& slots);

  bool evaluate(reactive::BindingIndex binding) override;

private:
  struct StackValue
  {
    std::int64_t number = 0;
    std::string text;
  };

  const Program& program_;
  SlotStore& slots_;
  std::vector<StackValue> stack_;
};
}
