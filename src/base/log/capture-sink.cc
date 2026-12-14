#include <mutex>
#include <nacar/base/log/log.hxx>
#include <nacar/test/capture-sink.hxx>
#include <vector>

namespace nacar::test
{
void CaptureSink::write(const log::Record& record)
{
  const std::scoped_lock lock{mutex_};
  records_.push_back(record);
}

std::vector<log::Record> CaptureSink::records() const
{
  const std::scoped_lock lock{mutex_};
  return records_;
}

void CaptureSink::clear()
{
  const std::scoped_lock lock{mutex_};
  records_.clear();
}
}
