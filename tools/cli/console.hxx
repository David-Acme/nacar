#pragma once

#include <cstdio>
#include <nacar/base/error/error-definition.hxx>

namespace nacar::cli
{
struct Console
{
  std::FILE* out;
  std::FILE* err;
};

void printError(const Console& console, const Error& error);
}
