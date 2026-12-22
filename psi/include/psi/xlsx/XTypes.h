#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>

namespace psi::xlsx {

/**
 * @brief XNull is the value of a cell that holds nothing
 *
 */
using XNull = std::nullptr_t;

/**
 * @brief XNumber
 *
 */
using XNumber = double;

/**
 * @brief XString is text in UTF-8
 *
 */
using XString = std::string;

/**
 * @brief XDate is a date, a time of day, or both, the way a workbook holds it: the number of days
 * since 1899-12-30, the time of day as the fraction of a day. The count is that of the 1900 date
 * system of Excel, the day 1900-02-29 that never was included: 1 is 1900-01-01, 61 is 1900-03-01,
 * 45319.5 is 2024-01-28 12:00.
 *
 */
struct XDate {
    double serial = 0;

    /// The parts of a date and a time.
    struct Parts {
        int year = 0;
        int month = 0; ///< 1 - 12
        int day = 0;   ///< 1 - 31
        int hour = 0;
        int minute = 0;
        double second = 0; ///< with milliseconds
    };

    /**
     * @brief Make a date from its parts (the calendar is not checked: month 13 is January of
     * the next year)
     */
    static XDate fromParts(int year, int month, int day, int hour = 0, int minute = 0, double second = 0);

    /**
     * @brief The parts of the date, the time rounded to milliseconds
     */
    Parts parts() const;

    /**
     * @brief Represents as text: "2024-01-28" for a date, "2024-01-28T12:07:00" for a date with a
     * time, "12:07:00" for a time alone (a number below 1); milliseconds are added when there
     * are any: "12:07:00.250"
     */
    std::string toString() const;

    bool operator==(const XDate &other) const
    {
        return !(serial < other.serial) && !(other.serial < serial);
    }
};

/**
 * @brief XError is the error a cell shows instead of a value: "#DIV/0!", "#N/A", "#REF!" ...
 *
 */
struct XError {
    std::string code;

    bool operator==(const XError &other) const = default;
};

/**
 * @brief XValue is what a cell holds
 *
 */
using XValue = std::variant<XNull, XNumber, XString, bool, XDate, XError>;

/**
 * @brief XCell is one cell: its value and, if the value is calculated, the formula (without the
 * leading '='). For a cell with a formula the value is what the program that saved the workbook
 * calculated last.
 *
 * How the cell looks (XStyle) is kept by the sheet beside the cells and is no part of XCell: two
 * cells with the same value and formula are equal whatever their formatting.
 *
 */
struct XCell {
    XValue value;
    std::string formula;

    bool operator==(const XCell &other) const = default;
};

/**
 * @brief XColor is a colour by its red, green and blue parts
 *
 */
struct XColor {
    uint8_t red = 0;
    uint8_t green = 0;
    uint8_t blue = 0;

    bool operator==(const XColor &other) const = default;
};

/**
 * @brief XFont is the font of a cell
 *
 */
struct XFont {
    std::string name; ///< empty: the font of the workbook, Calibri
    double size = 0;  ///< in points, up to 409; 0: the size of the workbook, 11
    bool bold = false;
    bool italic = false;

    bool operator==(const XFont &other) const
    {
        return name == other.name && !(size < other.size) && !(other.size < size) && bold == other.bold && italic == other.italic;
    }
};

/**
 * @brief XBorderLine is the line at one side of a cell
 *
 */
enum class XBorderLine : uint8_t
{
    NONE,
    THIN,
    DOUBLE
};

/**
 * @brief XBorder is the lines around a cell, each side with its own
 *
 */
struct XBorder {
    XBorderLine left = XBorderLine::NONE;
    XBorderLine right = XBorderLine::NONE;
    XBorderLine top = XBorderLine::NONE;
    XBorderLine bottom = XBorderLine::NONE;

    /// The same line at all four sides.
    static XBorder all(XBorderLine line)
    {
        return {line, line, line, line};
    }

    bool operator==(const XBorder &other) const = default;
};

/**
 * @brief XHorizontal is where the content of a cell stands between its left and right sides.
 * GENERAL is what a program does by itself: texts to the left, numbers to the right.
 *
 */
enum class XHorizontal : uint8_t
{
    GENERAL,
    LEFT,
    CENTER,
    RIGHT
};

/**
 * @brief XVertical is where the content of a cell stands between its top and its bottom
 *
 */
enum class XVertical : uint8_t
{
    BOTTOM,
    CENTER,
    TOP
};

/**
 * @brief XAlignment is the place and the direction of the content of a cell
 *
 */
struct XAlignment {
    XHorizontal horizontal = XHorizontal::GENERAL;
    XVertical vertical = XVertical::BOTTOM;
    uint8_t rotation = 0; ///< degrees the text is turned anticlockwise, 0 - 90
    bool wrap = false;    ///< a text longer than the cell is wide goes on in the next line

    bool operator==(const XAlignment &other) const = default;
};

/**
 * @brief XStyle is how a cell looks. A style that was not changed is that of a plain cell.
 *
 */
struct XStyle {
    std::optional<XColor> fill; ///< the colour of the background; none: no fill
    XFont font;
    XBorder border;
    XAlignment alignment;
    /// How a number is shown, written as in Excel: "0.0", "0.00", "#,##0", "0%". Empty: as the
    /// value asks for (a date as a date, a number in its general form). For a date it replaces
    /// the format of a date.
    std::string numberFormat;

    bool operator==(const XStyle &other) const = default;
};

} // namespace psi::xlsx
