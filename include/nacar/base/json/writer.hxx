#pragma once

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/base/json/json.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::json
{
class Writer
{
public:
  void null();
  void boolean(bool value);
  void integer(std::int64_t value);
  void number(double value);
  void string(std::string_view text);
  void beginArray();
  void endArray();
  void beginObject();
  void key(std::string_view name);
  void endObject();
  void value(const Value& item);
  void reject(Error error);
  Result<std::string> finish();

private:
  struct Frame
  {
    bool object = false;
    bool empty = true;
    bool keyWritten = false;
  };

  bool beginValue();
  void endValue();
  void copy(void* node);

  std::string out_;
  std::vector<Frame> frames_;
  bool complete_ = false;
  std::optional<Error> error_;
};
}
