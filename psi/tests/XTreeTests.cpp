#include "psi/test/TestHelper.h"
#include "psi/test/psi_mock.h"
#include "psi/test/psi_test.h"

#include "psi/xlsx/XlsxParser.h"
#include "psi/xml/XmlParser.h"

#include "TestTools.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

using namespace psi::xlsx;
using namespace psi::xlsx::test;
using namespace psi::test;

namespace {

/// A workbook with every kind of value.
XTree sample()
{
    XTree tree;
    XSheet *values = tree.addSheet("Values");
    values->setString(0, 0, "text");
    values->setString(0, 1, "");
    values->setNumber(0, 2, 1.5);
    values->setNumber(0, 3, -42);
    values->setBool(0, 4, true);
    values->setBool(0, 5, false);
    values->setDate(0, 6, XDate::fromParts(2024, 1, 28));
    values->setDate(0, 7, XDate::fromParts(2024, 1, 28, 12, 7, 30));
    values->setDate(0, 8, XDate {0.5});
    values->set(0, 9, XError {"#N/A"});
    values->setNumber(2, 0, 10);
    values->setNumber(3, 0, 20);
    values->setFormula(4, 0, "SUM(A3:A4)");
    values->setNumber(4, 1, 30);
    values->setFormula(4, 1, "A3+A4"); // a formula with the value calculated last
    values->setString(4, 2, "ab");
    values->setFormula(4, 2, "\"a\"&\"b\"");
    values->setBool(4, 3, true);
    values->setFormula(4, 3, "A3<A4");
    values->setString(100, 30, "far away");
    values->merge(6, 0, 7, 3);
    values->merge(9, 1, 9, 2);

    XSheet *second = tree.addSheet("\xD0\x9B\xD0\xB8\xD1\x81\xD1\x82 & <2>");
    second->setString(0, 0, "text"); // the same text as on the first sheet
    second->setNumber(1048575, 16383, 1);

    tree.addSheet("Empty");
    return tree;
}

} // namespace

TEST(XlsxTreeTests, a_new_workbook_has_no_sheets_and_cannot_be_written)
{
    XTree tree;
    EXPECT_TRUE(tree.isValid());
    EXPECT_EQ(tree.sheets().size(), 0u);
    EXPECT_TRUE(tree.sheet(size_t(0)) == nullptr);
    EXPECT_TRUE(tree.sheet("Sheet1") == nullptr);
    EXPECT_EQ(tree.toString(), "");
    EXPECT_FALSE(tree.saveToFile(std::string("never_written.xlsx")));
    EXPECT_EQ(tree.error(), "a workbook needs a sheet");
}

TEST(XlsxTreeTests, sheets_are_added_found_and_removed)
{
    XTree tree;
    XSheet *first = tree.addSheet("First");
    XSheet *second = tree.addSheet("Second sheet");
    XSheet *third = tree.addSheet("\xD0\xA2\xD1\x80\xD0\xB5\xD1\x82\xD0\xB8\xD0\xB9");
    ASSERT_TRUE(first != nullptr && second != nullptr && third != nullptr);
    EXPECT_TRUE(tree.getSheetNames() == std::vector<std::string>({"First", "Second sheet", "\xD0\xA2\xD1\x80\xD0\xB5\xD1\x82\xD0\xB8\xD0\xB9"}));
    EXPECT_TRUE(tree.sheet("First") == first);
    EXPECT_TRUE(tree.sheet(size_t(1)) == second);
    EXPECT_TRUE(tree.sheet(size_t(3)) == nullptr);
    EXPECT_TRUE(tree.sheet("first") == nullptr); // a lookup is by the exact name
    EXPECT_EQ(first->name(), "First");

    EXPECT_FALSE(tree.removeSheet("missing"));
    EXPECT_TRUE(tree.removeSheet("First"));
    EXPECT_TRUE(tree.getSheetNames() == std::vector<std::string>({"Second sheet", "\xD0\xA2\xD1\x80\xD0\xB5\xD1\x82\xD0\xB8\xD0\xB9"}));
    EXPECT_TRUE(tree.sheet(size_t(0)) == second);
    EXPECT_TRUE(tree.addSheet("First") != nullptr);
}

TEST(XlsxTreeTests, a_name_excel_would_not_take_is_refused)
{
    XTree tree;
    EXPECT_TRUE(tree.addSheet("") == nullptr);
    EXPECT_EQ(tree.error(), "the name of a sheet has 1 to 31 characters");
    EXPECT_TRUE(tree.addSheet(std::string(32, 'n')) == nullptr);
    EXPECT_TRUE(tree.addSheet(std::string(31, 'n')) != nullptr);
    // 31 letters outside ASCII are 62 bytes and still 31 characters
    std::string cyrillic;
    for (int i = 0; i < 31; ++i) {
        cyrillic += "\xD0\xB6";
    }
    EXPECT_TRUE(tree.addSheet(cyrillic) != nullptr);
    EXPECT_TRUE(tree.addSheet(cyrillic + "\xD0\xB6") == nullptr);

    for (const std::string name : {"a/b", "a\\b", "a:b", "a?b", "a*b", "a[b", "a]b", "'a", "a'"}) {
        EXPECT_TRUE(tree.addSheet(name) == nullptr) << name;
        EXPECT_EQ(tree.error(), "the name of a sheet may not have : \\ / ? * [ ] in it or an apostrophe at its start or end");
    }
    EXPECT_TRUE(tree.addSheet("it's fine") != nullptr);

    EXPECT_TRUE(tree.addSheet("Data") != nullptr);
    EXPECT_TRUE(tree.addSheet("Data") == nullptr);
    EXPECT_EQ(tree.error(), "there is a sheet with this name already");
    EXPECT_TRUE(tree.addSheet("DATA") == nullptr);
    EXPECT_EQ(tree.sheets().size(), 4u);
    EXPECT_TRUE(tree.isValid());
}

TEST(XlsxSheetTests, cells_are_set_read_and_emptied)
{
    XSheet sheet("s");
    EXPECT_EQ(sheet.rowCount(), 0u);
    EXPECT_EQ(sheet.columnCount(), 0u);
    EXPECT_TRUE(sheet.isEmpty(0, 0));
    EXPECT_TRUE(sheet.at(0, 0) == nullptr);
    EXPECT_EQ(sheet.getString(0, 0), "");
    EXPECT_TRUE(sheet.getNumber(0, 0) == 0.0);
    EXPECT_FALSE(sheet.getBool(0, 0));
    EXPECT_EQ(sheet.getFormula(0, 0), "");

    EXPECT_TRUE(sheet.setString(0, 0, "text"));
    EXPECT_TRUE(sheet.setNumber(1, 2, 2.5));
    EXPECT_TRUE(sheet.setBool(2, 1, true));
    EXPECT_TRUE(sheet.setDate(3, 0, XDate::fromParts(2024, 1, 28)));
    EXPECT_TRUE(sheet.set(4, 0, XError {"#DIV/0!"}));
    EXPECT_TRUE(sheet.setString(5, 0, "12.5"));
    EXPECT_EQ(sheet.rowCount(), 6u);
    EXPECT_EQ(sheet.columnCount(), 3u);
    EXPECT_EQ(sheet.cells().size(), 6u);

    EXPECT_EQ(sheet.getString(0, 0), "text");
    EXPECT_EQ(sheet.getString(1, 2), "2.5");
    EXPECT_EQ(sheet.getString(2, 1), "TRUE");
    EXPECT_EQ(sheet.getString(3, 0), "2024-01-28");
    EXPECT_EQ(sheet.getString(4, 0), "#DIV/0!");
    EXPECT_TRUE(sheet.getNumber(1, 2) == 2.5);
    EXPECT_TRUE(sheet.getNumber(2, 1) == 1.0);
    EXPECT_TRUE(sheet.getNumber(3, 0) == 45319.0);
    EXPECT_TRUE(sheet.getNumber(5, 0) == 12.5); // a text that is a number
    EXPECT_TRUE(sheet.getNumber(0, 0) == 0.0);
    EXPECT_TRUE(sheet.getBool(2, 1));
    EXPECT_TRUE(sheet.getBool(1, 2));
    EXPECT_FALSE(sheet.getBool(0, 0));

    // by the name of the cell
    ASSERT_TRUE(sheet.at("C2") != nullptr);
    EXPECT_TRUE(sheet.at("C2") == sheet.at(1, 2));
    EXPECT_TRUE(std::get<XNumber>(sheet.at("c2")->value) == 2.5);
    EXPECT_TRUE(sheet.at("D9") == nullptr);
    EXPECT_TRUE(sheet.at("not a cell") == nullptr);

    // the cells are kept row by row
    std::string order;
    for (const auto &[place, cell] : sheet.cells()) {
        order += XSheet::toRef(place.first, place.second) + " ";
    }
    EXPECT_EQ(order, "A1 C2 B3 A4 A5 A6 ");

    // a new value replaces the old one and removes the formula
    EXPECT_TRUE(sheet.setFormula(0, 0, "A2&A3"));
    EXPECT_EQ(sheet.getFormula(0, 0), "A2&A3");
    EXPECT_EQ(sheet.getString(0, 0), "text"); // the value stays as the one calculated last
    EXPECT_TRUE(sheet.setNumber(0, 0, 7));
    EXPECT_EQ(sheet.getFormula(0, 0), "");
    EXPECT_EQ(sheet.getString(0, 0), "7");

    // a formula alone
    EXPECT_TRUE(sheet.setFormula(7, 7, "1+1"));
    ASSERT_TRUE(sheet.at(7, 7) != nullptr);
    EXPECT_TRUE(std::holds_alternative<XNull>(sheet.at(7, 7)->value));
    EXPECT_FALSE(sheet.isEmpty(7, 7));
    EXPECT_TRUE(sheet.setFormula(7, 7, "")); // removing it empties the cell
    EXPECT_TRUE(sheet.isEmpty(7, 7));

    EXPECT_TRUE(sheet.set(1, 2, nullptr));
    EXPECT_TRUE(sheet.isEmpty(1, 2));
    EXPECT_FALSE(sheet.remove(1, 2));
    EXPECT_TRUE(sheet.remove(2, 1));
    EXPECT_EQ(sheet.cells().size(), 4u);

    // outside a sheet
    EXPECT_FALSE(sheet.setNumber(XSheet::MAX_ROWS, 0, 1));
    EXPECT_FALSE(sheet.setString(0, XSheet::MAX_COLUMNS, "x"));
    EXPECT_FALSE(sheet.setFormula(XSheet::MAX_ROWS, 0, "1"));
    EXPECT_TRUE(sheet.setNumber(XSheet::MAX_ROWS - 1, XSheet::MAX_COLUMNS - 1, 1));
    EXPECT_EQ(sheet.rowCount(), XSheet::MAX_ROWS);
    EXPECT_EQ(sheet.columnCount(), XSheet::MAX_COLUMNS);

    EXPECT_TRUE(sheet.merge(0, 0, 1, 1));
    EXPECT_TRUE(sheet.merge(5, 0, 5, 3));
    EXPECT_FALSE(sheet.merge(2, 2, 2, 2)); // one cell
    EXPECT_FALSE(sheet.merge(3, 3, 2, 4)); // the corners the wrong way round
    EXPECT_FALSE(sheet.merge(0, 0, XSheet::MAX_ROWS, 0));
    ASSERT_EQ(sheet.merges().size(), 2u);
    EXPECT_TRUE(sheet.merges()[1] == (XSheet::Merge {5, 0, 5, 3}));

    sheet.clear();
    EXPECT_EQ(sheet.cells().size(), 0u);
    EXPECT_EQ(sheet.merges().size(), 0u);
    EXPECT_EQ(sheet.name(), "s");
}

TEST(XlsxTreeTests, a_workbook_that_was_written_is_read_back_the_same)
{
    const XTree tree = sample();
    for (const int level : {0, 1, 6, 9}) {
        const std::string bytes = tree.toString(level);
        ASSERT_TRUE(!bytes.empty());
        const XTree back = XlsxParser::loadFromString(bytes);
        ASSERT_TRUE(back.isValid()) << "level " << level << ": " << back.error();
        EXPECT_TRUE(back.getSheetNames() == tree.getSheetNames());
        ASSERT_EQ(back.sheets().size(), 3u);
        for (size_t i = 0; i < 3; ++i) {
            EXPECT_TRUE(same(*tree.sheets()[i], *back.sheets()[i])) << "level " << level << ", sheet " << i;
        }
        // the same workbook gives the same bytes
        EXPECT_TRUE(tree.toString(level) == bytes);
    }

    const XTree back = XlsxParser::loadFromString(tree.toString());
    const XSheet *values = back.sheet("Values");
    ASSERT_TRUE(values != nullptr);
    EXPECT_EQ(values->getString(0, 0), "text");
    EXPECT_TRUE(std::holds_alternative<XString>(values->at(0, 1)->value)); // an empty text is not an empty cell
    EXPECT_TRUE(std::holds_alternative<XNumber>(values->at(0, 2)->value));
    EXPECT_TRUE(std::holds_alternative<bool>(values->at(0, 4)->value));
    EXPECT_TRUE(std::holds_alternative<XDate>(values->at(0, 6)->value));
    EXPECT_EQ(values->getString(0, 6), "2024-01-28");
    EXPECT_EQ(values->getString(0, 7), "2024-01-28T12:07:30");
    EXPECT_EQ(values->getString(0, 8), "12:00:00");
    EXPECT_TRUE(std::get<XError>(values->at(0, 9)->value).code == "#N/A");
    EXPECT_EQ(values->getFormula(4, 0), "SUM(A3:A4)");
    EXPECT_TRUE(std::holds_alternative<XNull>(values->at(4, 0)->value));
    EXPECT_EQ(values->getFormula(4, 1), "A3+A4");
    EXPECT_TRUE(values->getNumber(4, 1) == 30.0);
    EXPECT_EQ(values->getFormula(4, 2), "\"a\"&\"b\"");
    EXPECT_EQ(values->getString(4, 2), "ab");
    EXPECT_EQ(values->getFormula(4, 3), "A3<A4");
    EXPECT_TRUE(values->getBool(4, 3));
    EXPECT_EQ(values->getString(100, 30), "far away");
    EXPECT_EQ(values->rowCount(), 101u);
    EXPECT_EQ(values->columnCount(), 31u);
    ASSERT_EQ(values->merges().size(), 2u);
    EXPECT_TRUE(values->merges()[0] == (XSheet::Merge {6, 0, 7, 3}));
    EXPECT_EQ(back.sheet(size_t(1))->getString(1048575, 16383), "1");
    EXPECT_EQ(back.sheet("Empty")->cells().size(), 0u);
}

TEST(XlsxTreeTests, every_text_comes_back_as_it_was)
{
    using namespace std::string_literals;
    const std::vector<std::string> texts = {
        "plain",
        "",
        " ",
        " leading",
        "trailing ",
        "\ttab at the start",
        "multi\nline\n",
        "carriage\rreturn and \r\n both",
        "<tag attr=\"v\">&amp;</tag> ' ]]>",
        "_x0041_ is not the letter A",
        "control \x01 \x1F \x7F characters",
        "nul\0inside"s,
        "=SUM(A1) is a text, not a formula",
        "12345",
        "TRUE",
        "\xD0\xBF\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82 \xE2\x82\xAC \xF0\x9F\x98\x80",
        std::string(40000, 'x') + " long",
    };
    XTree tree;
    XSheet *sheet = tree.addSheet("Texts");
    for (size_t i = 0; i < texts.size(); ++i) {
        sheet->setString(static_cast<uint32_t>(i), 0, texts[i]);
        sheet->setString(static_cast<uint32_t>(i), 1, texts[i]);
        sheet->setFormula(static_cast<uint32_t>(i), 1, "A1"); // as the result of a formula it is stored in another way
    }
    const XTree back = XlsxParser::loadFromString(tree.toString());
    ASSERT_TRUE(back.isValid()) << back.error();
    for (size_t i = 0; i < texts.size(); ++i) {
        const auto row = static_cast<uint32_t>(i);
        ASSERT_TRUE(back.sheet(size_t(0))->at(row, 0) != nullptr) << i;
        EXPECT_TRUE(std::get<XString>(back.sheet(size_t(0))->at(row, 0)->value) == texts[i]) << "text " << i;
        EXPECT_TRUE(std::get<XString>(back.sheet(size_t(0))->at(row, 1)->value) == texts[i]) << "formula result " << i;
    }

    // bytes that are not UTF-8 cannot be stored: they come back as the replacement character
    XTree bad;
    bad.addSheet("s")->setString(0, 0, "a\xFF" "b");
    const XTree badBack = XlsxParser::loadFromString(bad.toString());
    ASSERT_TRUE(badBack.isValid()) << badBack.error();
    EXPECT_EQ(badBack.sheet(size_t(0))->getString(0, 0), "a\xEF\xBF\xBD" "b");
}

TEST(XlsxTreeTests, every_number_comes_back_as_it_was)
{
    const std::vector<double> numbers = {0.0,     -0.0,    1.0,      -1.0,     0.1,   0.1 + 0.2, 1.0 / 3, 1e15, 1e16, 1e21, 1e300, 1e-300,
                                         5e-324,  2.5e-7,  123456789.123456789, 45319.50486111111, (std::numeric_limits<double>::max)(),
                                         (std::numeric_limits<double>::lowest)(), (std::numeric_limits<double>::min)()};
    XTree tree;
    XSheet *sheet = tree.addSheet("Numbers");
    for (size_t i = 0; i < numbers.size(); ++i) {
        sheet->setNumber(static_cast<uint32_t>(i), 0, numbers[i]);
    }
    // what is no number cannot be stored: the cell shows the error Excel has for it
    sheet->setNumber(0, 1, std::numeric_limits<double>::quiet_NaN());
    sheet->setNumber(1, 1, std::numeric_limits<double>::infinity());
    sheet->setDate(2, 1, XDate {std::numeric_limits<double>::infinity()});

    const XTree back = XlsxParser::loadFromString(tree.toString());
    ASSERT_TRUE(back.isValid()) << back.error();
    const XSheet *read = back.sheet(size_t(0));
    for (size_t i = 0; i < numbers.size(); ++i) {
        const auto row = static_cast<uint32_t>(i);
        ASSERT_TRUE(read->at(row, 0) != nullptr) << i;
        EXPECT_TRUE(std::get<XNumber>(read->at(row, 0)->value) == numbers[i]) << "number " << i << ": " << read->getString(row, 0);
    }
    for (uint32_t row = 0; row < 3; ++row) {
        ASSERT_TRUE(read->at(row, 1) != nullptr);
        EXPECT_TRUE(std::get<XError>(read->at(row, 1)->value).code == "#NUM!");
    }
}

TEST(XlsxTreeTests, a_large_sheet_comes_back_and_equal_texts_are_stored_once)
{
    XTree tree;
    XSheet *sheet = tree.addSheet("Large");
    Random random(5);
    for (uint32_t row = 0; row < 2000; ++row) {
        for (uint32_t column = 0; column < 20; ++column) {
            switch (random.below(5)) {
            case 0:
                sheet->setNumber(row, column, static_cast<double>(random.next()) / 7.0);
                break;
            case 1:
                sheet->setString(row, column, "word " + std::to_string(random.below(50)));
                break;
            case 2:
                sheet->setBool(row, column, random.below(2) == 0);
                break;
            case 3:
                sheet->setDate(row, column, XDate {static_cast<double>(40000 + random.below(5000))});
                break;
            default:
                break; // nothing in the cell
            }
        }
    }
    const std::string bytes = tree.toString();
    const XTree back = XlsxParser::loadFromString(bytes);
    ASSERT_TRUE(back.isValid()) << back.error();
    EXPECT_TRUE(same(tree, back));
    EXPECT_TRUE(back.sheet(size_t(0))->cells().size() > 30000u);

    // about 8000 cells hold one of 50 texts: the part with the texts lists each once
    const psi::zip::ZTree archive = psi::zip::ZipParser::loadFromString(bytes);
    ASSERT_TRUE(archive.isValid());
    const psi::xml::XTree strings = psi::xml::XmlParser::loadFromString(archive.getString("xl/sharedStrings.xml"));
    ASSERT_TRUE(strings.isValid()) << strings.error();
    EXPECT_EQ(strings.root()->getAttribute("uniqueCount"), "50");
    EXPECT_EQ(strings.root()->children().size(), 50u);
}

TEST(XlsxTreeTests, the_file_has_the_parts_a_workbook_needs)
{
    const std::string bytes = sample().toString();
    const psi::zip::ZTree archive = psi::zip::ZipParser::loadFromString(bytes);
    ASSERT_TRUE(archive.isValid()) << archive.error();
    EXPECT_TRUE(archive.getNames() == std::vector<std::string>({
                                          "[Content_Types].xml",
                                          "_rels/.rels",
                                          "xl/workbook.xml",
                                          "xl/_rels/workbook.xml.rels",
                                          "xl/worksheets/sheet1.xml",
                                          "xl/worksheets/sheet2.xml",
                                          "xl/worksheets/sheet3.xml",
                                          "xl/styles.xml",
                                          "xl/sharedStrings.xml",
                                      }));
    for (const auto &file : archive.files()) {
        const psi::xml::XTree part = psi::xml::XmlParser::loadFromString(archive.getString(file.name));
        EXPECT_TRUE(part.isValid()) << file.name << ": " << part.error();
    }

    // every part but the relationships is listed with its type
    const psi::xml::XTree types = psi::xml::XmlParser::loadFromString(archive.getString("[Content_Types].xml"));
    EXPECT_EQ(types.root()->getChildren("Override").size(), 6u);
    EXPECT_EQ(types.root()->getChildren("Default").size(), 2u);

    const psi::xml::XTree workbook = psi::xml::XmlParser::loadFromString(archive.getString("xl/workbook.xml"));
    const auto sheets = workbook.root()->child("sheets")->getChildren("sheet");
    ASSERT_EQ(sheets.size(), 3u);
    EXPECT_EQ(sheets[0]->getAttribute("name"), "Values");
    EXPECT_EQ(sheets[0]->getAttribute("r:id"), "rId1");
    EXPECT_EQ(sheets[2]->getAttribute("sheetId"), "3");
    // the workbook has formulas without results: the program that opens it must calculate
    ASSERT_TRUE(workbook.root()->child("calcPr") != nullptr);
    EXPECT_EQ(workbook.root()->child("calcPr")->getAttribute("fullCalcOnLoad"), "1");

    const psi::xml::XTree sheet = psi::xml::XmlParser::loadFromString(archive.getString("xl/worksheets/sheet1.xml"));
    EXPECT_EQ(sheet.root()->child("dimension")->getAttribute("ref"), "A1:AE101");
    EXPECT_EQ(sheet.root()->child("mergeCells")->getAttribute("count"), "2");
    EXPECT_EQ(sheet.root()->child("mergeCells")->children()[0]->getAttribute("ref"), "A7:D8");

    // a workbook without formulas does not ask for a calculation
    XTree plain;
    plain.addSheet("s")->setNumber(0, 0, 1);
    const psi::zip::ZTree plainArchive = psi::zip::ZipParser::loadFromString(plain.toString());
    const psi::xml::XTree plainWorkbook = psi::xml::XmlParser::loadFromString(plainArchive.getString("xl/workbook.xml"));
    EXPECT_TRUE(plainWorkbook.root()->child("calcPr") == nullptr);
}

TEST(XlsxTreeTests, a_workbook_is_saved_to_a_file_and_loaded_from_it)
{
    XTree tree = sample();
    ASSERT_TRUE(tree.saveToFile(std::string("xlsx_saved_narrow.xlsx"))) << tree.error();
    ASSERT_TRUE(tree.saveToFile(std::wstring(L"xlsx_saved_wide.xlsx"), 1)) << tree.error();
    EXPECT_TRUE(readFile("xlsx_saved_narrow.xlsx") == tree.toString());

    const XTree narrow = XlsxParser::loadFromFile(std::string("xlsx_saved_narrow.xlsx"));
    const XTree wide = XlsxParser::loadFromFile(std::wstring(L"xlsx_saved_wide.xlsx"));
    ASSERT_TRUE(narrow.isValid()) << narrow.error();
    ASSERT_TRUE(wide.isValid()) << wide.error();
    EXPECT_TRUE(same(tree, narrow));
    EXPECT_TRUE(same(tree, wide));

    EXPECT_FALSE(tree.saveToFile(std::string("no_such_directory/saved.xlsx")));
    EXPECT_EQ(tree.error(), "cannot open the file for writing");

    std::remove("xlsx_saved_narrow.xlsx");
    std::remove("xlsx_saved_wide.xlsx");
}

namespace {

/// FNV-1a: a number that changes when any byte does.
uint64_t fingerprint(const std::string &bytes)
{
    uint64_t hash = 14695981039346656037ull;
    for (const char c : bytes) {
        hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    }
    return hash;
}

} // namespace

// The bytes of workbooks without formatting, as they were written before formatting came.
TEST(XlsxTreeTests, a_workbook_without_formatting_is_written_as_the_same_bytes_as_before)
{
    const std::string packed = sample().toString();
    const std::string stored = sample().toString(0);
    EXPECT_EQ(packed.size(), 3291u);
    EXPECT_EQ(fingerprint(packed), 6789742072371191948ull);
    EXPECT_EQ(stored.size(), 6248u);
    EXPECT_EQ(fingerprint(stored), 10828419046489165474ull);

    XTree plain;
    plain.addSheet("s");
    const std::string empty = plain.toString(0);
    EXPECT_EQ(empty.size(), 4047u);
    EXPECT_EQ(fingerprint(empty), 12172324470375288492ull);
}
