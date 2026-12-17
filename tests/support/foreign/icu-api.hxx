#pragma once

#include <cstdint>

using UChar = std::uint16_t;
using UDate = double;

enum UErrorCode : int;
enum UDateFormatStyle : int;
enum UDateTimePatternMatchOptions : int;
enum UListFormatterType : int;
enum UListFormatterWidth : int;
enum UNumberFormatAttribute : int;
enum UNumberFormatStyle : int;
enum UNumberFormatTextAttribute : int;

struct UDateFormat;
struct UDateTimePatternGenerator;
struct UFieldPosition;
struct UListFormatter;
struct UNumberFormat;
struct UParseError;

extern "C" {
void u_getVersion(std::uint8_t* versionArray);
UChar* u_strFromUTF8(UChar* dest, std::int32_t destCapacity,
                     std::int32_t* pDestLength, const char* src,
                     std::int32_t srcLength, UErrorCode* pErrorCode);
char* u_strToUTF8(char* dest, std::int32_t destCapacity,
                  std::int32_t* pDestLength, const UChar* src,
                  std::int32_t srcLength, UErrorCode* pErrorCode);
UDateFormat* udat_open(UDateFormatStyle timeStyle, UDateFormatStyle dateStyle,
                       const char* locale, const UChar* tzID,
                       std::int32_t tzIDLength, const UChar* pattern,
                       std::int32_t patternLength, UErrorCode* status);
std::int32_t udat_format(const UDateFormat* format, UDate dateToFormat,
                         UChar* result, std::int32_t resultLength,
                         UFieldPosition* position, UErrorCode* status);
void udat_close(UDateFormat* format);
UDateTimePatternGenerator* udatpg_open(const char* locale,
                                       UErrorCode* pErrorCode);
void udatpg_close(UDateTimePatternGenerator* dtpg);
std::int32_t udatpg_getBestPatternWithOptions(
    UDateTimePatternGenerator* dtpg, const UChar* skeleton, std::int32_t length,
    UDateTimePatternMatchOptions options, UChar* bestPattern,
    std::int32_t capacity, UErrorCode* pErrorCode);
UNumberFormat* unum_open(UNumberFormatStyle style, const UChar* pattern,
                         std::int32_t patternLength, const char* locale,
                         UParseError* parseErr, UErrorCode* status);
void unum_close(UNumberFormat* fmt);
std::int32_t unum_formatDecimal(const UNumberFormat* fmt, const char* number,
                                std::int32_t length, UChar* result,
                                std::int32_t resultLength, UFieldPosition* pos,
                                UErrorCode* status);
void unum_setAttribute(UNumberFormat* fmt, UNumberFormatAttribute attr,
                       std::int32_t newValue);
void unum_setTextAttribute(UNumberFormat* fmt, UNumberFormatTextAttribute tag,
                           const UChar* newValue, std::int32_t newValueLength,
                           UErrorCode* status);
UListFormatter* ulistfmt_openForType(const char* locale,
                                     UListFormatterType type,
                                     UListFormatterWidth width,
                                     UErrorCode* status);
void ulistfmt_close(UListFormatter* listfmt);
std::int32_t ulistfmt_format(const UListFormatter* listfmt,
                             const UChar* const* strings,
                             const std::int32_t* stringLengths,
                             std::int32_t stringCount, UChar* result,
                             std::int32_t resultCapacity, UErrorCode* status);
std::int32_t uloc_countAvailable();
const char* uloc_getAvailable(std::int32_t n);
}
