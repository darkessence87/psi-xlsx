#include "psi/test/TestHelper.h"
#include "psi/test/psi_mock.h"
#include "psi/test/psi_test.h"

#include "Internal.h"
#include "psi/xlsx/XSheet.h"
#include "psi/xml/XNode.h"

#include <limits>
#include <string>
#include <tuple>
#include <vector>

using namespace psi::xlsx;
using namespace psi::xlsx::detail;
using namespace psi::test;

TEST(XlsxInternalTests, a_number_is_written_in_its_shortest_form_and_read_back)
{
    EXPECT_EQ(formatNumber(0), "0");
    EXPECT_EQ(formatNumber(-0.0), "0");
    EXPECT_EQ(formatNumber(1.5), "1.5");
    EXPECT_EQ(formatNumber(100), "100");
    EXPECT_EQ(formatNumber(-42), "-42");
    EXPECT_EQ(formatNumber(0.1), "0.1");
    EXPECT_EQ(formatNumber(1.0 / 3), "0.3333333333333333");
    EXPECT_EQ(formatNumber(123456789012.0), "123456789012");
    EXPECT_EQ(formatNumber(1e21), "1e+21");

    for (const double value : {0.1 + 0.2, 1e300, 1e-300, 5e-324, 123456789.123456789, -2.5e-7, (std::numeric_limits<double>::max)(),
                               (std::numeric_limits<double>::lowest)(), 45319.50486111111}) {
        double back = 0;
        ASSERT_TRUE(parseNumber(formatNumber(value), back)) << formatNumber(value);
        EXPECT_TRUE(back == value) << formatNumber(value);
    }

    double value = 0;
    EXPECT_TRUE(parseNumber("1e5", value));
    EXPECT_TRUE(value == 100000.0);
    EXPECT_TRUE(parseNumber("-0.25", value));
    EXPECT_TRUE(value == -0.25);
    for (const std::string text : {"", " ", "abc", "1.5x", " 1", "1 ", "+", "nan", "inf", "1e999", "0x10", "1,5"}) {
        EXPECT_FALSE(parseNumber(text, value)) << text;
    }
}

TEST(XlsxInternalTests, characters_xml_cannot_hold_are_escaped_the_way_excel_does)
{
    using namespace std::string_literals;
    EXPECT_EQ(escapeText("plain \t and \n stay"), "plain \t and \n stay");
    EXPECT_EQ(escapeText("a\rb"), "a_x000D_b");
    EXPECT_EQ(escapeText("\x01\x1F"), "_x0001__x001F_");
    EXPECT_EQ(escapeText("nul\0here"s), "nul_x0000_here");
    // a text that looks like an escape must not be read as one
    EXPECT_EQ(escapeText("_x0041_"), "_x005F_x0041_");
    EXPECT_EQ(escapeText("_x004_ _y0041_ _x00G1_"), "_x004_ _y0041_ _x00G1_");

    EXPECT_EQ(unescapeText("a_x000D_b"), "a\rb");
    EXPECT_EQ(unescapeText("_x0041__x00e9__x20AC_"), "A\xC3\xA9\xE2\x82\xAC");
    EXPECT_EQ(unescapeText("_x005F_x0041_"), "_x0041_");
    EXPECT_EQ(unescapeText("_xZZZZ_ _x41_ _x0041"), "_xZZZZ_ _x41_ _x0041");
    EXPECT_EQ(unescapeText("_xD800_"), ""); // half of a surrogate pair

    for (const std::string text : {"", "_", "__x0041__", "\r\n\t", "_x005F_", "a_x000D_b", "_x_x0001_", "\x02_x0002_\x02"}) {
        EXPECT_EQ(unescapeText(escapeText(text)), text) << escapeText(text);
    }
}

TEST(XlsxInternalTests, a_number_format_is_a_date_format_if_it_shows_a_date_or_a_time)
{
    // built-in formats
    for (const unsigned id : {14u, 15u, 16u, 17u, 18u, 19u, 20u, 21u, 22u, 27u, 36u, 45u, 46u, 47u, 50u, 58u}) {
        EXPECT_TRUE(isDateFormat(id, "")) << id;
    }
    for (const unsigned id : {0u, 1u, 2u, 3u, 4u, 9u, 10u, 11u, 12u, 13u, 23u, 26u, 37u, 44u, 48u, 49u, 59u, 163u}) {
        EXPECT_FALSE(isDateFormat(id, "")) << id;
    }
    // formats of the workbook's own
    for (const std::string code : {"yyyy-mm-dd", "yyyy\\-mm\\-dd", "dd/mm/yyyy hh:mm", "h:mm AM/PM", "[h]:mm:ss", "[mm]:ss", "[$-409]d-mmm-yy",
                                   "mmm", "\"on\" d.m.yy", "[Red]hh:mm", "General;d"}) {
        EXPECT_TRUE(isDateFormat(164, code)) << code;
    }
    for (const std::string code : {"0.00", "#,##0", "0%", "0.0E+00", "General", "@", "[Red]0.00", "[>100]0", "#,##0.00\"d\"", "\"day\" 0",
                                   "0\\d", "0_d", "0*d", "\"unclosed d", "[unclosed d", ""}) {
        EXPECT_FALSE(isDateFormat(164, code)) << code;
    }
    // a built-in number below 164 is never taken by its text
    EXPECT_FALSE(isDateFormat(2, "yyyy"));
}

TEST(XlsxInternalTests, a_shared_formula_is_moved_to_the_cell_it_is_used_in)
{
    const std::vector<std::tuple<std::string, long, long, std::string>> cases = {
        {"A1+B2", 1, 1, "B2+C3"},
        {"A1+B2", 0, 0, "A1+B2"},
        {"$A$1+A$1+$A1", 2, 3, "$A$1+D$1+$A3"},
        {"SUM(A1:B2)", 1, 0, "SUM(A2:B3)"},
        {"SUM($A$1:B2)*2", 3, 1, "SUM($A$1:C5)*2"},
        {"IFERROR(TO_MS(I2), \"\")", 1, 0, "IFERROR(TO_MS(I3), \"\")"},
        {"\"A1\"&A1&\"say \"\"B2\"\"\"", 1, 0, "\"A1\"&A2&\"say \"\"B2\"\"\""},
        {"'A1 sheet'!A1+Sheet1!B2+'it''s A1'!C3", 1, 1, "'A1 sheet'!B2+Sheet1!C3+'it''s A1'!D4"},
        {"LOG10(A1)+A1B+AB12_X+X.A1+A1.X", 1, 0, "LOG10(A2)+A1B+AB12_X+X.A1+A1.X"},
        {"TRUE+ABS(A1)+PI()", 1, 0, "TRUE+ABS(A2)+PI()"},
        {"1.5+2E3*A1+10", 0, 1, "1.5+2E3*B1+10"},
        {"a1+b2", 1, 1, "B2+C3"},
        {"A:A+1:1+$B:C+$2:3", 1, 1, "B:B+2:2+$B:D+$2:4"},
        {"Z9", 0, 1, "AA9"},
        {"AA9", 0, -1, "Z9"},
        {"A1", -1, 0, "#REF!"},
        {"A1", 0, -1, "#REF!"},
        {"XFD1", 0, 1, "#REF!"},
        {"A1048576", 1, 0, "#REF!"},
        {"SUM(A1:B2)", -1, 0, "SUM(#REF!)"},
        {"A1048577+XFE1+A0", 1, 1, "A1048577+XFE1+A0"}, // no cells of a sheet: left as they are
        {"", 1, 1, ""},
        {"\"unclosed A1", 1, 1, "\"unclosed A1"},
    };
    for (const auto &[formula, rows, columns, expected] : cases) {
        EXPECT_EQ(shiftFormula(formula, rows, columns), expected) << formula;
    }
}

TEST(XlsxInternalTests, a_date_is_the_count_of_days_excel_uses)
{
    EXPECT_TRUE(XDate::fromParts(1900, 1, 1).serial == 1.0);
    EXPECT_TRUE(XDate::fromParts(1900, 2, 28).serial == 59.0);
    EXPECT_TRUE(XDate::fromParts(1900, 3, 1).serial == 61.0); // 60 is the 29th of February 1900 that never was
    EXPECT_TRUE(XDate::fromParts(1970, 1, 1).serial == 25569.0);
    EXPECT_TRUE(XDate::fromParts(2000, 1, 1).serial == 36526.0);
    EXPECT_TRUE(XDate::fromParts(2024, 1, 28).serial == 45319.0);
    EXPECT_TRUE(XDate::fromParts(2024, 2, 29).serial == 45351.0);
    EXPECT_TRUE(XDate::fromParts(2024, 1, 28, 12).serial == 45319.5);
    EXPECT_TRUE(XDate::fromParts(2024, 1, 28, 6, 0, 0).serial == 45319.25);
    EXPECT_TRUE(XDate::fromParts(9999, 12, 31).serial == 2958465.0);
    EXPECT_TRUE(XDate::fromParts(2023, 13, 1) == XDate::fromParts(2024, 1, 1));
    EXPECT_TRUE(XDate::fromParts(2024, 0, 1) == XDate::fromParts(2023, 12, 1));

    EXPECT_EQ((XDate {1}).toString(), "1900-01-01");
    EXPECT_EQ((XDate {59}).toString(), "1900-02-28");
    EXPECT_EQ((XDate {60}).toString(), "1900-02-29");
    EXPECT_EQ((XDate {61}).toString(), "1900-03-01");
    EXPECT_EQ((XDate {45319}).toString(), "2024-01-28");
    EXPECT_EQ((XDate {45319.5}).toString(), "2024-01-28T12:00:00");
    EXPECT_EQ((XDate {2958465}).toString(), "9999-12-31");
    EXPECT_EQ((XDate {0.5}).toString(), "12:00:00");
    EXPECT_EQ((XDate {0}).toString(), "00:00:00");
    EXPECT_EQ(XDate::fromParts(2024, 1, 28, 12, 7, 0.25).toString(), "2024-01-28T12:07:00.250");
    EXPECT_EQ(XDate::fromParts(2024, 1, 28, 23, 59, 59).toString(), "2024-01-28T23:59:59");
    // less than half a millisecond before midnight is the next day, not 23:59:60
    EXPECT_EQ((XDate {45319.999999999}).toString(), "2024-01-29");

    // every day of four centuries and every second of a day come back
    for (int year : {1900, 1999, 2000, 2024, 2100, 2400}) {
        for (int month = 1; month <= 12; ++month) {
            for (int day : {1, 15, 28}) {
                const XDate::Parts parts = XDate::fromParts(year, month, day, 13, 14, 15).parts();
                EXPECT_TRUE(parts.year == year && parts.month == month && parts.day == day) << year << "-" << month << "-" << day;
                EXPECT_TRUE(parts.hour == 13 && parts.minute == 14 && parts.second == 15.0) << year << "-" << month << "-" << day;
            }
        }
    }
    for (int second = 0; second < 86400; second += 7) {
        const XDate::Parts parts = XDate::fromParts(2024, 6, 30, second / 3600, second / 60 % 60, second % 60).parts();
        EXPECT_TRUE(parts.day == 30 && parts.hour == second / 3600 && parts.minute == second / 60 % 60 && parts.second == second % 60)
            << second;
    }

    XDate date;
    ASSERT_TRUE(parseIsoDate("2024-01-28", date));
    EXPECT_TRUE(date.serial == 45319.0);
    ASSERT_TRUE(parseIsoDate("2024-01-28T12:00:00Z", date));
    EXPECT_TRUE(date.serial == 45319.5);
    ASSERT_TRUE(parseIsoDate("2024-01-28 06:00", date));
    EXPECT_TRUE(date.serial == 45319.25);
    ASSERT_TRUE(parseIsoDate("2024-01-28T12:07:00.250", date));
    EXPECT_EQ(date.toString(), "2024-01-28T12:07:00.250");
    ASSERT_TRUE(parseIsoDate("12:00", date));
    EXPECT_TRUE(date.serial == 0.5);
    for (const std::string text : {"", "x", "2024-1-28", "2024-13-01", "2024-01-32", "2024-01-28T", "2024-01-28x", "2024-01-28T25:00", "12:60",
                                   "12", "2024-01-28T12:00:00+01:00"}) {
        EXPECT_FALSE(parseIsoDate(text, date)) << text;
    }
}

TEST(XlsxInternalTests, a_cell_has_a_name_and_a_place)
{
    EXPECT_EQ(XSheet::toRef(0, 0), "A1");
    EXPECT_EQ(XSheet::toRef(1, 2), "C2");
    EXPECT_EQ(XSheet::toRef(0, 25), "Z1");
    EXPECT_EQ(XSheet::toRef(0, 26), "AA1");
    EXPECT_EQ(XSheet::toRef(0, 701), "ZZ1");
    EXPECT_EQ(XSheet::toRef(0, 702), "AAA1");
    EXPECT_EQ(XSheet::toRef(1048575, 16383), "XFD1048576");
    EXPECT_EQ(XSheet::toRef(1048576, 0), "");
    EXPECT_EQ(XSheet::toRef(0, 16384), "");

    uint32_t row = 9;
    uint32_t column = 9;
    ASSERT_TRUE(XSheet::fromRef("A1", row, column));
    EXPECT_TRUE(row == 0 && column == 0);
    ASSERT_TRUE(XSheet::fromRef("c2", row, column));
    EXPECT_TRUE(row == 1 && column == 2);
    ASSERT_TRUE(XSheet::fromRef("$C$2", row, column));
    EXPECT_TRUE(row == 1 && column == 2);
    ASSERT_TRUE(XSheet::fromRef("XFD1048576", row, column));
    EXPECT_TRUE(row == 1048575 && column == 16383);
    for (const std::string ref : {"", "A", "1", "A0", "A01", "XFE1", "A1048577", "A1B", "A 1", "A-1", "AAAA1", "$", "$$A1", "A1:B2", "@1", "[1"}) {
        EXPECT_FALSE(XSheet::fromRef(ref, row, column)) << ref;
    }
    // every column and a spread of rows come back
    for (uint32_t c = 0; c < XSheet::MAX_COLUMNS; ++c) {
        const uint32_t r = (c * 7919u) % XSheet::MAX_ROWS;
        ASSERT_TRUE(XSheet::fromRef(XSheet::toRef(r, c), row, column));
        ASSERT_TRUE(row == r && column == c) << XSheet::toRef(r, c);
    }
}

TEST(XlsxInternalTests, text_is_put_into_xml_the_same_way_psi_xml_does)
{
    // the sheets are written as text at once; what a tree of psi-xml would give is the measure
    const auto viaTree = [](const std::string &text) {
        psi::xml::XNode node("t");
        node.setText(text);
        const std::string whole = node.toString();
        return whole == "<t/>" ? std::string() : whole.substr(3, whole.size() - 7);
    };
    const auto direct = [](const std::string &text) {
        std::string out = "kept";
        appendXml(out, text);
        return out.substr(4);
    };
    using namespace std::string_literals;
    for (const std::string &text : {""s, "plain"s, "a & b < c > d \" '"s, "line\nfeed\ttab\rreturn"s, "\x01\x1F\x7F nul \0 inside"s,
                                    "\xD0\xBF\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82 \xE2\x82\xAC \xF0\x9F\x98\x80"s, "cut \xD0"s, "cut \xE2\x82"s,
                                    "cut \xF0\x9F\x98"s, "\xC0\x80 \xED\xA0\x80 \xEF\xBF\xBE \xEF\xBF\xBF \xF4\x90\x80\x80 \xF8\x88\x80\x80\x80 \xFF"s,
                                    "]]> &amp; &#13;"s}) {
        EXPECT_EQ(direct(text), viaTree(text));
    }
    // pieces that are and are not UTF-8, in any order
    const std::vector<std::string> pieces = {"a",        "&",        "<",        ">",    "\r",       "\n",       "\t",           "\x02",
                                             "\x7F",     "\x80",     "\xBF",     "\xC1", "\xC2",     "\xD0\xBF", "\xE0\x9F\xBF", "\xE0\xA0\x80",
                                             "\xED\x9F\xBF", "\xED\xA0\x80", "\xEF\xBF\xBD", "\xEF\xBF\xBE", "\xF0\x8F\xBF\xBF", "\xF0\x90\x80\x80",
                                             "\xF4\x8F\xBF\xBF", "\xF4\x90\x80\x80", "\xF5", "\xE2\x82", "\xF0\x9F", " "};
    uint64_t state = 4242;
    for (int round = 0; round < 20000; ++round) {
        std::string text;
        state = state * 6364136223846793005ull + 1442695040888963407ull;
        for (uint64_t n = (state >> 60) + 1, bits = state >> 8; n > 0; --n, bits /= pieces.size()) {
            text += pieces[bits % pieces.size()];
        }
        ASSERT_TRUE(direct(text) == viaTree(text)) << "round " << round;
    }
}
