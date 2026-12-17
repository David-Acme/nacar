#pragma once

#include <cstdint>
#include <freetype/freetype.h>
#include <map>
#include <nacar/base/error/result.hxx>
#include <string>
#include <utility>
#include <vector>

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

  struct FaceInfo
  {
    std::string familyName;
    std::uint16_t weight;
    bool italic;
    std::uint32_t faceCount;
  };

  Result<bool> drawable(const std::string& path, std::uint32_t faceIndex);
  Result<std::string> familyName(const std::string& path,
                                 std::uint32_t faceIndex);
  Result<FaceInfo> faceInfo(const std::string& path, std::uint32_t faceIndex);
  Result<bool> covers(const std::string& path, std::uint32_t faceIndex,
                      char32_t codePoint);

private:
  struct CodePointRange
  {
    char32_t first;
    char32_t last;
  };

  Result<void> ensureLibrary();
  Result<std::vector<CodePointRange>> coverageOf(const std::string& path,
                                                 std::uint32_t faceIndex);

  FT_Library library_ = nullptr;
  std::map<std::pair<std::string, std::uint32_t>, bool> cache_;
  std::map<std::pair<std::string, std::uint32_t>, std::vector<CodePointRange>>
      coverage_;
};
}
