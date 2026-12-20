#pragma once

#include "psi/xlsx/XTypes.h"

#include <string>
#include <string_view>

namespace psi::xlsx::detail {

/// A number in its shortest form that reads back as the same number: "1.5", "100", "1e+21".
std::string formatNumber(double value);

/// @return false if @p text as a whole is not the text of a finite number.
bool parseNumber(std::string_view text, double &value);

/**
 * @brief Text as a workbook stores it: a character that xml cannot hold (a control character,
 * and a carriage return, which xml would turn into a line feed) is written as _xHHHH_, and a
 * text that looks like such an escape gets its underscore escaped.
 */
std::string escapeText(std::string_view text);

/**
 * @brief Append @p text as the content of an xml element, the way psi-xml writes it: & < > and a
 * carriage return as references, what xml cannot hold (other control characters, bytes that are
 * not UTF-8) as U+FFFD.
 */
void appendXml(std::string &out, std::string_view text);

/// The opposite of escapeText().
std::string unescapeText(std::string_view text);

/**
 * @brief Whether a number format shows a date or a time.
 * @param id the number of the format; the formats below 164 are built in
 * @param code the text of a format the workbook defines itself, empty for a built-in one
 */
bool isDateFormat(unsigned id, std::string_view code);

/**
 * @brief A formula as it is for a cell @p rows below and @p columns to the right of the cell it
 * was written for: names of cells move with it, the parts fixed with '$' stay. A name that would
 * leave the sheet becomes #REF!.
 */
std::string shiftFormula(std::string_view formula, long rows, long columns);

/// "2024-01-28", "2024-01-28T12:07:00.5Z", "12:07:00". @return false if it is no such text.
bool parseIsoDate(std::string_view text, XDate &date);

/// The number of UTF-16 units the UTF-8 text has (how Excel counts the length of a name).
size_t utf16Length(std::string_view text);

} // namespace psi::xlsx::detail
