#pragma once

#include <cstddef>
#include <cstdint>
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
 */
struct XCell {
    XValue value;
    std::string formula;

    bool operator==(const XCell &other) const = default;
};

} // namespace psi::xlsx
