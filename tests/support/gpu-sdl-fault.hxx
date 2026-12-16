#pragma once

#include <cstdint>

namespace nacar::test
{
enum class SdlCall : std::uint8_t
{
  initSubsystem,
  createProperties,
  createTransferBuffer,
  createBuffer,
  createTexture,
  createShader,
  createPipeline,
  waitForFences,
  acquireCommands,
  mapTransferBuffer,
  submitCommands,
  waitForIdle,
  count
};

void armSdlFault(SdlCall call, std::uint32_t passes = 0);
void disarmSdlFaults();
}
