#include "Internal.h"

#include <charconv>
#include <cmath>
#include <cstdio>

#include "psi/xlsx/XSheet.h"

#pragma clang diagnostic ignored "-Wunsafe-buffer-usage"
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage-in-libc-call"

namespace psi::xlsx::detail {

namespace {

bool isDigit(char c) noexcept
{
    return c >= '0' && c <= '9';
}

bool isLetter(char c) noexcept
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

int hexValue(char c) noexcept
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

/// Whether "_xHHHH_" stands at @p at; @p code receives HHHH.
bool isEscape(std::string_view text, size_t at, unsigned &code) noexcept
{
    if (text.size() - at < 7 || text[at] != '_' || text[at + 1] != 'x' || text[at + 6] != '_') {
        return false;
    }
    code = 0;
    for (size_t i = at + 2; i < at + 6; ++i) {
        const int digit = hexValue(text[i]);
        if (digit < 0) {
            return false;
        }
        code = code * 16 + static_cast<unsigned>(digit);
    }
    return true;
}

void appendUtf8(std::string &out, unsigned code)
{
    if (code < 0x80) {
        out.push_back(static_cast<char>(code));
    } else if (code < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (code >> 6)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xE0 | (code >> 12)));
        out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    }
}

/// The letters of a column ("A", "XFD") as its number from 0; -1 if there is no such column.
long columnNumber(std::string_view letters) noexcept
{
    long number = 0;
    for (const char c : letters) {
        number = number * 26 + ((c | 0x20) - 'a' + 1);
    }
    return number >= 1 && number <= static_cast<long>(XSheet::MAX_COLUMNS) ? number - 1 : -1;
}

std::string columnLetters(long column)
{
    std::string letters;
    for (long n = column + 1; n > 0; n = (n - 1) / 26) {
        letters.insert(letters.begin(), static_cast<char>('A' + (n - 1) % 26));
    }
    return letters;
}

/// One end of a reference in a formula: "$A", "12", "$B$7".
struct RefPart {
    bool fixedColumn = false;
    bool fixedRow = false;
    long column = -1; ///< from 0, -1 if the part names no column
    long row = -1;    ///< from 0, -1 if the part names no row
    size_t length = 0;
};

/// Read "[$]letters" and "[$]digits", each optional, at @p at.
RefPart readRefPart(std::string_view text, size_t at) noexcept
{
    RefPart part;
    size_t i = at;
    size_t mark = i;
    if (i < text.size() && text[i] == '$') {
        ++i;
    }
    size_t start = i;
    while (i < text.size() && isLetter(text[i]) && i - start < 4) {
        ++i;
    }
    if (i > start && i - start <= 3) {
        part.column = columnNumber(text.substr(start, i - start));
        if (part.column < 0) {
            return RefPart {};
        }
        part.fixedColumn = text[mark] == '$';
        mark = i;
    } else {
        i = mark; // no column: a '$' read belongs to the row
    }
    if (i < text.size() && text[i] == '$') {
        ++i;
    }
    start = i;
    long row = 0;
    while (i < text.size() && isDigit(text[i]) && i - start < 8) {
        row = row * 10 + (text[i] - '0');
        ++i;
    }
    if (i > start) {
        if (row < 1 || row > static_cast<long>(XSheet::MAX_ROWS) || text[start] == '0') {
            return RefPart {};
        }
        part.row = row - 1;
        part.fixedRow = text[mark] == '$';
    } else {
        i = mark;
    }
    part.length = i - at;
    return part;
}

/// The part moved; false if it leaves the sheet.
bool appendMoved(std::string &out, const RefPart &part, long rows, long columns)
{
    if (part.column >= 0) {
        const long column = part.fixedColumn ? part.column : part.column + columns;
        if (column < 0 || column >= static_cast<long>(XSheet::MAX_COLUMNS)) {
            return false;
        }
        if (part.fixedColumn) {
            out.push_back('$');
        }
        out.append(columnLetters(column));
    }
    if (part.row >= 0) {
        const long row = part.fixedRow ? part.row : part.row + rows;
        if (row < 0 || row >= static_cast<long>(XSheet::MAX_ROWS)) {
            return false;
        }
        if (part.fixedRow) {
            out.push_back('$');
        }
        out.append(std::to_string(row + 1));
    }
    return true;
}

/// A character that can be part of a name (of a function, a table, a defined name).
bool isWordChar(char c) noexcept
{
    return isLetter(c) || isDigit(c) || c == '_' || c == '.' || static_cast<unsigned char>(c) >= 0x80;
}

} // namespace

std::string formatNumber(double value)
{
    if (!std::isfinite(value)) {
        return "0";
    }
    if (value == 0) {
        return "0"; // also for -0
    }
    char buffer[40];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    return std::string(buffer, result.ptr);
}

bool parseNumber(std::string_view text, double &value)
{
    // from_chars takes no leading '+' and no surrounding spaces; a workbook has neither
    if (text.empty()) {
        return false;
    }
    const char *begin = text.data();
    const char *end = begin + text.size();
    const auto result = std::from_chars(begin, end, value);
    return result.ec == std::errc() && result.ptr == end && std::isfinite(value);
}

std::string escapeText(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        unsigned code = 0;
        if (c == '_' && isEscape(text, i, code)) {
            out.append("_x005F_"); // the underscore itself, so the rest is not read as an escape
        } else if (static_cast<unsigned char>(c) < 0x20 && c != '\t' && c != '\n') {
            char buffer[8];
            std::snprintf(buffer, sizeof(buffer), "_x%04X_", static_cast<unsigned>(static_cast<unsigned char>(c)));
            out.append(buffer);
        } else {
            out.push_back(c);
        }
    }
    return out;
}

/// The number of bytes of the character at @p p in well-formed UTF-8 that xml may hold; 0 if
/// there is none. @p p is not ASCII.
static size_t utf8Length(const char *p, const char *end) noexcept
{
    const auto byte = [p](size_t i) { return static_cast<unsigned char>(p[i]); };
    const auto follows = [&](size_t i) { return (byte(i) & 0xC0u) == 0x80u; };
    const unsigned c = byte(0);
    const auto left = static_cast<size_t>(end - p);
    if (c < 0xC2) {
        return 0; // a byte that only follows, or an overlong form
    }
    if (c < 0xE0) {
        return left >= 2 && follows(1) ? 2 : 0;
    }
    if (c < 0xF0) {
        if (left < 3 || !follows(1) || !follows(2)) {
            return 0;
        }
        if ((c == 0xE0 && byte(1) < 0xA0) || (c == 0xED && byte(1) >= 0xA0)) {
            return 0; // overlong; surrogates
        }
        if (c == 0xEF && byte(1) == 0xBF && byte(2) >= 0xBE) {
            return 0; // U+FFFE, U+FFFF
        }
        return 3;
    }
    if (c < 0xF5) {
        if (left < 4 || !follows(1) || !follows(2) || !follows(3)) {
            return 0;
        }
        if ((c == 0xF0 && byte(1) < 0x90) || (c == 0xF4 && byte(1) >= 0x90)) {
            return 0; // overlong; above U+10FFFF
        }
        return 4;
    }
    return 0;
}

void appendXml(std::string &out, std::string_view text)
{
    const char *at = text.data();
    const char *const end = at + text.size();
    const char *plain = at; // start of the run that is copied as it is
    while (at != end) {
        const auto c = static_cast<unsigned char>(*at);
        if (c >= 0x20 && c < 0x80 && c != '&' && c != '<' && c != '>') {
            ++at;
            continue;
        }
        const char *replacement = nullptr;
        size_t length = 1;
        if (c == '&') {
            replacement = "&amp;";
        } else if (c == '<') {
            replacement = "&lt;";
        } else if (c == '>') {
            replacement = "&gt;";
        } else if (c == '\r') {
            replacement = "&#13;";
        } else if (c < 0x20) {
            replacement = c == '\n' || c == '\t' ? nullptr : "\xEF\xBF\xBD";
        } else {
            length = utf8Length(at, end);
            if (length == 0) {
                replacement = "\xEF\xBF\xBD";
                length = 1;
            }
        }
        if (replacement != nullptr) {
            out.append(plain, static_cast<size_t>(at - plain));
            out.append(replacement);
            plain = at + length;
        }
        at += length;
    }
    out.append(plain, static_cast<size_t>(end - plain));
}

std::string unescapeText(std::string_view text)
{
    if (text.find("_x") == std::string_view::npos) {
        return std::string(text);
    }
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size();) {
        unsigned code = 0;
        if (text[i] == '_' && isEscape(text, i, code)) {
            // half of a surrogate pair cannot be given as UTF-8: it is dropped
            if (code < 0xD800 || code > 0xDFFF) {
                appendUtf8(out, code);
            }
            i += 7;
        } else {
            out.push_back(text[i++]);
        }
    }
    return out;
}

bool isDateFormat(unsigned id, std::string_view code)
{
    // the built-in date and time formats (ECMA-376, 18.8.30, and the ones for east Asian dates)
    if ((id >= 14 && id <= 22) || (id >= 27 && id <= 36) || (id >= 45 && id <= 47) || (id >= 50 && id <= 58)) {
        return true;
    }
    if (id < 164 || code.empty()) {
        return false;
    }
    // A format of the workbook's own: a date if it has a date or time letter outside quoted text,
    // escaped characters and [...] (colours, conditions; [h] and [mm] are elapsed time).
    for (size_t i = 0; i < code.size(); ++i) {
        const char c = code[i];
        if (c == '"') {
            const size_t close = code.find('"', i + 1);
            if (close == std::string_view::npos) {
                return false;
            }
            i = close;
        } else if (c == '\\' || c == '_' || c == '*') {
            ++i; // the next character is shown as it is
        } else if (c == '[') {
            const size_t close = code.find(']', i + 1);
            if (close == std::string_view::npos) {
                return false;
            }
            const std::string_view inside = code.substr(i + 1, close - i - 1);
            if (!inside.empty() && inside.find_first_not_of("hHmMsS") == std::string_view::npos) {
                return true;
            }
            i = close;
        } else if (c == 'd' || c == 'D' || c == 'm' || c == 'M' || c == 'y' || c == 'Y' || c == 'h' || c == 'H' || c == 's'
                   || c == 'S') {
            return true;
        } else if (c == 'G' || c == 'g') {
            // "General" has no date letters, although it has letters
            if (code.size() - i >= 7) {
                i += 6;
            }
        }
    }
    return false;
}

std::string shiftFormula(std::string_view formula, long rows, long columns)
{
    std::string out;
    out.reserve(formula.size() + 8);
    for (size_t i = 0; i < formula.size();) {
        const char c = formula[i];

        // a text or a quoted sheet name: as it is, up to the closing quote
        if (c == '"' || c == '\'') {
            size_t close = formula.find(c, i + 1);
            close = close == std::string_view::npos ? formula.size() : close + 1;
            out.append(formula.substr(i, close - i));
            i = close;
            continue;
        }

        const bool wordBefore = i > 0 && (isWordChar(formula[i - 1]) || formula[i - 1] == '$');
        if (!wordBefore && (c == '$' || isLetter(c) || isDigit(c))) {
            RefPart first = readRefPart(formula, i);
            size_t end = i + first.length;
            RefPart second;
            bool range = false;
            if (first.length != 0 && end < formula.size() && formula[end] == ':') {
                second = readRefPart(formula, end + 1);
                // both ends of the same kind: cells (A1:B2), columns (A:B) or rows (1:2)
                if (second.length != 0 && (second.column >= 0) == (first.column >= 0) && (second.row >= 0) == (first.row >= 0)) {
                    range = true;
                    end += 1 + second.length;
                }
            }
            const bool cell = first.column >= 0 && first.row >= 0;
            const char next = end < formula.size() ? formula[end] : '\0';
            // "LOG10(" is a function, "Sheet1!" a sheet, "A1B" a name: not names of cells
            const bool ends = !isWordChar(next) && next != '(' && next != '!' && next != '$';
            if (first.length != 0 && (cell || range) && ends) {
                std::string moved;
                bool inside = appendMoved(moved, first, rows, columns);
                if (range) {
                    moved.push_back(':');
                    inside = appendMoved(moved, second, rows, columns) && inside;
                }
                out.append(inside ? moved : "#REF!");
                i = end;
                continue;
            }
        }

        // anything else; a word goes as a whole, so that no part of it is taken for a cell
        if (isWordChar(c) || c == '$') {
            size_t end = i + 1;
            while (end < formula.size() && (isWordChar(formula[end]) || formula[end] == '$')) {
                ++end;
            }
            out.append(formula.substr(i, end - i));
            i = end;
        } else {
            out.push_back(c);
            ++i;
        }
    }
    return out;
}

bool parseIsoDate(std::string_view text, XDate &date)
{
    const auto number = [&text](size_t at, size_t count, int &value) {
        if (text.size() < at + count) {
            return false;
        }
        value = 0;
        for (size_t i = at; i < at + count; ++i) {
            if (!isDigit(text[i])) {
                return false;
            }
            value = value * 10 + (text[i] - '0');
        }
        return true;
    };

    int year = 1899;
    int month = 12;
    int day = 30; // a time alone counts from the day 0
    size_t at = 0;
    bool hasDate = false;
    if (text.size() >= 10 && text[4] == '-' && text[7] == '-') {
        if (!number(0, 4, year) || !number(5, 2, month) || !number(8, 2, day) || month < 1 || month > 12 || day < 1 || day > 31) {
            return false;
        }
        hasDate = true;
        at = 10;
        if (at == text.size()) {
            date = XDate::fromParts(year, month, day);
            return true;
        }
        if (text[at] != 'T' && text[at] != ' ') {
            return false;
        }
        ++at;
    }

    int hour = 0;
    int minute = 0;
    int whole = 0;
    if (!number(at, 2, hour) || text.size() < at + 5 || text[at + 2] != ':' || !number(at + 3, 2, minute) || hour > 24 || minute > 59) {
        return false;
    }
    at += 5;
    double second = 0;
    if (at < text.size() && text[at] == ':') {
        if (!number(at + 1, 2, whole) || whole > 60) {
            return false;
        }
        at += 3;
        second = whole;
        if (at < text.size() && text[at] == '.') {
            double scale = 0.1;
            for (++at; at < text.size() && isDigit(text[at]); ++at) {
                second += (text[at] - '0') * scale;
                scale /= 10;
            }
        }
    }
    if (at < text.size() && text[at] == 'Z') {
        ++at;
    }
    if (at != text.size()) {
        return false;
    }
    date = hasDate ? XDate::fromParts(year, month, day, hour, minute, second)
                   : XDate {(hour * 3600.0 + minute * 60.0 + second) / 86400.0};
    return true;
}

size_t utf16Length(std::string_view text)
{
    size_t length = 0;
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if ((byte & 0xC0u) != 0x80u) {
            length += byte >= 0xF0 ? 2 : 1; // outside the basic plane: two units
        }
    }
    return length;
}

} // namespace psi::xlsx::detail
