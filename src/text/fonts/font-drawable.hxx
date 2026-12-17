#pragma once

#include <cstdint>
#include <freetype/freetype.h>
#include <map>
#include <nacar/base/error/result.hxx>
#include <string>
#include <utility>

namespace nacar::text::fonts
{
class FaceDrawability
{
public:
  FaceDrawability() = default;
  ~FaceDrawability();
  FaceDrawability(const FaceDrawability&) = delete;
  FaceDrawability& operator=(const FaceDrawability&) = delete;
  FaceDrawability(FaceDrawability&&) = delete;
  FaceDrawability& operator=(FaceDrawability&&) = delete;

  Result<bool> drawable(const std::string& path, std::uint32_t faceIndex);
  Result<std::string> familyName(const std::string& path,
                                 std::uint32_t faceIndex);

private:
  Result<void> ensureLibrary();

  FT_Library library_ = nullptr;
  std::map<std::pair<std::string, std::uint32_t>, bool> cache_;
};
}
