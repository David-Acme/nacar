#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <string_view>
#include <vector>

namespace nacar::json
{
inline constexpr std::size_t MAX_DEPTH = 128;
inline constexpr std::size_t MAX_INPUT_BYTES = std::size_t{16} * 1024U * 1024U;

enum class Kind : std::uint8_t
{
  null,
  boolean,
  integer,
  number,
  string,
  array,
  object,
};

namespace detail
{
struct Tree;
}

class Writer;
class Document;

class Value
{
public:
  Kind kind() const;
  Result<bool> boolean() const;
  Result<std::int64_t> integer() const;
  Result<double> number() const;
  Result<std::string_view> string() const;
  Result<std::vector<Value>> elements() const;
  bool contains(std::string_view name) const;
  Result<Value> member(std::string_view name) const;

private:
  explicit Value(void* node) : node_{node} {}

  void* node_ = nullptr;

  friend class Document;
  friend class Writer;
};

class Document
{
public:
  Document(const Document&) = delete;
  Document& operator=(const Document&) = delete;
  Document(Document&& other) noexcept;
  Document& operator=(Document&& other) noexcept;
  ~Document();

  Value root() const;

private:
  explicit Document(std::unique_ptr<detail::Tree> tree);

  std::unique_ptr<detail::Tree> tree_;

  friend Result<Document> parse(std::string_view text);
};

Result<Document> parse(std::string_view text);
}
