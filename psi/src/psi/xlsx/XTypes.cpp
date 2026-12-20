#include "psi/xlsx/XTypes.h"

#include <cmath>
#include <cstdio>

#pragma clang diagnostic ignored "-Wunsafe-buffer-usage-in-libc-call"

namespace psi::xlsx {

namespace {

// Days of the calendar counted from 1970-01-01 (the algorithms of H. Hinnant).

constexpr long long daysFromCivil(long long year, int month, int day) noexcept
{
    year -= month <= 2 ? 1 : 0;
    const long long era = (year >= 0 ? year : year - 399) / 400;
    const long long yearOfEra = year - era * 400;
    const long long dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const long long dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
    return era * 146097 + dayOfEra - 719468;
}

void civilFromDays(long long days, int &year, int &month, int &day) noexcept
{
    days += 719468;
    const long long era = (days >= 0 ? days : days - 146096) / 146097;
    const long long dayOfEra = days - era * 146097;
    const long long yearOfEra = (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
    const long long dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
    const long long shifted = (5 * dayOfYear + 2) / 153;
    day = static_cast<int>(dayOfYear - (153 * shifted + 2) / 5 + 1);
    month = static_cast<int>(shifted < 10 ? shifted + 3 : shifted - 9);
    year = static_cast<int>(yearOfEra + era * 400 + (month <= 2 ? 1 : 0));
}

/// 1899-12-30, the day 0 of the count for the days from 1900-03-01 on.
constexpr long long DAY_ZERO = daysFromCivil(1899, 12, 30);

/// The day that never was: 1900-02-29. Excel counts it, so the days before it are one less.
constexpr long long FAKE_DAY = 60;

} // namespace

XDate XDate::fromParts(int year, int month, int day, int hour, int minute, double second)
{
    // months outside 1..12 move the year
    long long months = static_cast<long long>(year) * 12 + (month - 1);
    const long long wholeYear = (months >= 0 ? months : months - 11) / 12;
    const int wholeMonth = static_cast<int>(months - wholeYear * 12) + 1;

    long long days = daysFromCivil(wholeYear, wholeMonth, 1) + (day - 1) - DAY_ZERO;
    if (days <= FAKE_DAY) {
        --days; // before 1900-03-01
    }
    return XDate {static_cast<double>(days) + (hour * 3600.0 + minute * 60.0 + second) / 86400.0};
}

XDate::Parts XDate::parts() const
{
    Parts result;
    if (!std::isfinite(serial)) {
        return result;
    }
    double whole = std::floor(serial);
    // the time in milliseconds, so that 0.999999 of a day is not 23:59:60
    long long milliseconds = std::llround((serial - whole) * 86400000.0);
    if (milliseconds >= 86400000) {
        milliseconds -= 86400000;
        whole += 1;
    }
    const auto days = static_cast<long long>(whole);
    if (days == FAKE_DAY) {
        result.year = 1900;
        result.month = 2;
        result.day = 29;
    } else {
        civilFromDays(DAY_ZERO + (days < FAKE_DAY ? days + 1 : days), result.year, result.month, result.day);
    }
    result.hour = static_cast<int>(milliseconds / 3600000);
    result.minute = static_cast<int>(milliseconds / 60000 % 60);
    result.second = static_cast<double>(milliseconds % 60000) / 1000.0;
    return result;
}

std::string XDate::toString() const
{
    const Parts p = parts();
    const auto whole = static_cast<int>(p.second);
    const int milliseconds = static_cast<int>(std::lround((p.second - whole) * 1000.0));
    const bool hasTime = p.hour != 0 || p.minute != 0 || whole != 0 || milliseconds != 0;
    const bool timeOnly = serial >= 0 && serial < 1;

    char buffer[64];
    std::string out;
    if (!timeOnly) {
        std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d", p.year, p.month, p.day);
        out = buffer;
        if (!hasTime) {
            return out;
        }
        out.push_back('T');
    }
    std::snprintf(buffer, sizeof(buffer), "%02d:%02d:%02d", p.hour, p.minute, whole);
    out += buffer;
    if (milliseconds != 0) {
        std::snprintf(buffer, sizeof(buffer), ".%03d", milliseconds);
        out += buffer;
    }
    return out;
}

} // namespace psi::xlsx
