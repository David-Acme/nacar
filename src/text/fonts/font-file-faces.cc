#include "text/fonts/font-file-faces.hxx"

#include "text/fonts/fonts-errors.hxx"

#include <cstddef>
#include <harfbuzz/hb-ot.h>
#include <harfbuzz/hb.h>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <string>
#include <utility>
#include <vector>

namespace nacar::text::fonts
{
namespace
{
struct HarfBuzzBlobDeleter
{
  void operator()(hb_blob_t* blob) const noexcept { hb_blob_destroy(blob); }
};

struct HarfBuzzFaceDeleter
{
  void operator()(hb_face_t* face) const noexcept { hb_face_destroy(face); }
};

using BlobHandle = std::unique_ptr<hb_blob_t, HarfBuzzBlobDeleter>;
using FaceHandle = std::unique_ptr<hb_face_t, HarfBuzzFaceDeleter>;

std::string nameOf(hb_face_t* face, hb_ot_name_id_t nameId)
{
  if (nameId == HB_OT_NAME_ID_INVALID) {
    return {};
  }
  const auto length =
      hb_ot_name_get_utf8(face, nameId, HB_LANGUAGE_INVALID, nullptr, nullptr);
  if (length == 0) {
    return {};
  }
  auto text = std::string(static_cast<std::size_t>(length) + 1, '\0');
  auto written = static_cast<unsigned int>(text.size());
  hb_ot_name_get_utf8(face, nameId, HB_LANGUAGE_INVALID, &written, text.data());
  text.resize(written);
  return text;
}

std::vector<std::string> postScriptNamesOf(hb_face_t* face)
{
  auto names = std::vector<std::string>{};
  const auto keep = [&names](std::string name) {
    if (!name.empty()) {
      names.push_back(std::move(name));
    }
  };
  keep(nameOf(face, HB_OT_NAME_ID_POSTSCRIPT_NAME));
  const auto instances = hb_ot_var_get_named_instance_count(face);
  for (auto index = 0U; index < instances; ++index) {
    keep(nameOf(face,
                hb_ot_var_named_instance_get_postscript_name_id(face, index)));
  }
  return names;
}
}

Result<std::vector<FontFileFace>> readFontFileFaces(const std::string& path)
{
  const auto blob = BlobHandle{hb_blob_create_from_file_or_fail(path.c_str())};
  if (!blob) {
    return fail(text_errors::FILE_UNREADABLE, "the file cannot be mapped");
  }
  const auto count = hb_face_count(blob.get());
  if (count == 0) {
    return fail(text_errors::NO_FACES, "HarfBuzz finds no face in the file");
  }
  auto faces = std::vector<FontFileFace>{};
  faces.reserve(count);
  for (auto index = 0U; index < count; ++index) {
    const auto face = FaceHandle{hb_face_create_or_fail(blob.get(), index)};
    if (!face) {
      return fail(text_errors::NOT_A_FONT_FILE,
                  "HarfBuzz cannot read the face of the file");
    }
    faces.push_back(
        FontFileFace{.postScriptNames = postScriptNamesOf(face.get())});
  }
  return faces;
}
}
