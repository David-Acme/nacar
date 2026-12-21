#pragma once

struct ExternalSource
{
  virtual ~ExternalSource() = default;
  virtual int getText(int start, int length, int flags) = 0;
};
