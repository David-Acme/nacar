#include "gates/gate-errors.hxx"
#include "gates/process.hxx"

#include <nacar/base/error/result.hxx>

namespace nacar::gates
{
bool measurementSupported()
{
  return false;
}

Result<ProcessResult> runProcess(const ProcessRequest&)
{
  return fail(gate_errors::UNSUPPORTED_PLATFORM,
              "sizes and timings are measured on Linux only");
}
}
