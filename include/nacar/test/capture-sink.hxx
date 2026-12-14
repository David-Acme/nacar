#pragma once

#include <mutex>
#include <nacar/base/log/log.hxx>
#include <vector>

namespace nacar::test
{
class CaptureSink final : public log::Sink
{
public:
  void write(const log::Record& record) override;
  std::vector<log::Record> records() const;
  void clear();

private:
  mutable std::mutex mutex_;
  std::vector<log::Record> records_;
};
}
