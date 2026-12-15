#pragma once

#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale.hxx>
#include <string>
#include <string_view>

namespace nacar
{
class LocaleBackend
{
public:
  virtual ~LocaleBackend() = default;

  virtual std::string_view name() const = 0;
  virtual Result<std::string>
  formatDateTime(const DateTimeRequest& request) const = 0;
  virtual Result<std::string>
  formatNumber(const NumberRequest& request) const = 0;
  virtual Result<std::string>
  formatPercent(const NumberRequest& request) const = 0;
  virtual Result<std::string>
  formatMoney(const MoneyRequest& request) const = 0;
  virtual Result<std::string> formatList(const ListRequest& request) const = 0;
};

std::unique_ptr<LocaleBackend> makeInvariantBackend();
Result<std::string> decimalText(DecimalValue value);
}
