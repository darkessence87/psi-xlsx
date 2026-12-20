#include "psi/test/TestHelper.h"
#include "psi/test/psi_mock.h"
#include "psi/test/psi_test.h"

#include "psi/xlsx/XlsxParser.h"

#include "TestTools.h"

#include <string>
#include <utility>
#include <vector>

using namespace psi::xlsx;
using namespace psi::xlsx::test;
using namespace psi::test;

namespace {

const std::string FIXTURE = "xlsx_test_data/sheets.xlsx";

/// The error for a hand-written workbook; "valid" if it was read.
std::string errorOf(const Package &package)
{
    const XTree tree = XlsxParser::loadFromString(package.toString());
    if (tree.isValid()) {
        return "valid";
    }
    return tree.sheets().empty() ? tree.error() : "not valid, but has sheets";
}

} // namespace

TEST(XlsxParserTests, a_workbook_saved_by_a_spreadsheet_program_is_read)
{
    const XTree tree = XlsxParser::loadFromFile(FIXTURE);
    ASSERT_TRUE(tree.isValid()) << tree.error();
    EXPECT_EQ(tree.error(), "");
    const std::string third = "\xD0\x9F\xD0\xB0\xD0\xB2\xD1\x88\xD0\xB8\xD0\xB9 \xD0\xBE\xD1\x80\xD0\xB0\xD0\xBA\xD1\x83\xD0\xBB "
                              "\xD0\x94\xD0\xB0\xD1\x83\xD1\x81\xD0\xB8\xD0\xBD\xD1\x8C";
    EXPECT_TRUE(tree.getSheetNames() == std::vector<std::string>({"Template", "Artificer Xymox", third}));

    // the file has 1000 rows on each sheet, most of them cells with formatting only
    const XSheet *first = tree.sheet("Template");
    ASSERT_TRUE(first != nullptr);
    EXPECT_EQ(first->rowCount(), 57u);
    EXPECT_EQ(first->columnCount(), 20u);
    EXPECT_EQ(first->cells().size(), 430u);
    EXPECT_EQ(first->merges().size(), 2u);
    EXPECT_EQ(first->getString(0, 8), "Timestamp WL");
    EXPECT_TRUE(first->at("I1") == first->at(0, 8));
    EXPECT_EQ(first->getString(0, 11), "Name");
    EXPECT_EQ(first->getString(1, 8), "00:00:00.0");
    EXPECT_TRUE(first->isEmpty(0, 0));

    // a formula with the text it gave last
    ASSERT_TRUE(first->at("K2") != nullptr);
    EXPECT_EQ(first->at("K2")->formula, "TO_TIME(J2)");
    EXPECT_TRUE(std::get<XString>(first->at("K2")->value) == "Loading...");
    // a formula written once for a column: every cell gets it, moved to its row
    EXPECT_EQ(first->getFormula(1, 9), "IFERROR(TO_MS(I2), \"\")");
    EXPECT_EQ(first->getFormula(2, 9), "IFERROR(TO_MS(I3), \"\")");
    EXPECT_EQ(first->getFormula(18, 9), "IFERROR(TO_MS(I19), \"\")");
    EXPECT_EQ(first->getFormula(2, 10), "TO_TIME(J3)");

    const XSheet *second = tree.sheet(size_t(1));
    ASSERT_TRUE(second != nullptr);
    EXPECT_EQ(second->rowCount(), 76u);
    EXPECT_EQ(second->cells().size(), 679u);
    EXPECT_EQ(second->getString(0, 0), "00:00:19.249");
    EXPECT_EQ(second->getString(0, 1), "Artificer Xy'mox gains Decipher Relic from Artificer Xy'mox");
    ASSERT_TRUE(second->at("J2") != nullptr);
    EXPECT_TRUE(std::holds_alternative<XNumber>(second->at("J2")->value));
    EXPECT_TRUE(second->getNumber(1, 9) == 0.0);

    const XSheet *last = tree.sheet(third);
    ASSERT_TRUE(last != nullptr);
    EXPECT_EQ(last->columnCount(), 25u);
    EXPECT_EQ(last->cells().size(), 724u);
    EXPECT_EQ(last->getString(1, 21), "\xD0\x91\xD0\xBE\xD1\x81\xD1\x81, \xD0\xBA\xD1\x80\xD0\xB0\xD1\x82\xD0\xBA\xD0\xB8\xD0\xB9 "
                                      "\xD0\xBB\xD0\xB8\xD0\xBA\xD0\xB1\xD0\xB5\xD0\xB7");

    // from memory and by a wide name it is the same workbook
    const XTree fromString = XlsxParser::loadFromString(readFile(FIXTURE));
    const XTree wide = XlsxParser::loadFromFile(std::wstring(FIXTURE.begin(), FIXTURE.end()));
    ASSERT_TRUE(fromString.isValid() && wide.isValid());
    EXPECT_TRUE(same(tree, fromString));
    EXPECT_TRUE(same(tree, wide));
}

TEST(XlsxParserTests, the_workbook_read_and_written_again_holds_the_same_cells)
{
    const XTree tree = XlsxParser::loadFromFile(FIXTURE);
    ASSERT_TRUE(tree.isValid()) << tree.error();
    const std::string bytes = tree.toString();
    ASSERT_TRUE(!bytes.empty());
    const XTree back = XlsxParser::loadFromString(bytes);
    ASSERT_TRUE(back.isValid()) << back.error();
    EXPECT_TRUE(same(tree, back));
    // and once more: what was written is stable
    EXPECT_TRUE(back.toString() == bytes);
}

TEST(XlsxParserTests, every_kind_of_cell_is_read)
{
    Package package;
    package.strings = "<sst><si><t>zero</t></si>"
                      "<si><r><rPr><b/></rPr><t>ri</t></r><r><t xml:space=\"preserve\">ch </t></r><rPh><t>PHONETIC</t></rPh></si>"
                      "<si><t>a_x000D_b _x005F_x0041_</t></si></sst>";
    package.styles = "<styleSheet><numFmts><numFmt numFmtId=\"164\" formatCode=\"yyyy\\-mm\\-dd\"/>"
                     "<numFmt numFmtId=\"165\" formatCode=\"0.00\"/></numFmts>"
                     "<cellXfs><xf numFmtId=\"0\"/><xf numFmtId=\"14\"/><xf numFmtId=\"165\"/><xf numFmtId=\"164\"/></cellXfs></styleSheet>";
    package.sheet = sheetWith(
        "<row r=\"1\">"
        "<c r=\"A1\"><v>1.5</v></c>"
        "<c r=\"B1\" t=\"n\"><v>-2e3</v></c>"
        "<c r=\"C1\" t=\"s\"><v>1</v></c>"
        "<c r=\"D1\" t=\"str\"><v>direct</v></c>"
        "<c r=\"E1\" t=\"inlineStr\"><is><t>in</t><r><t>line</t></r></is></c>"
        "<c r=\"F1\" t=\"b\"><v>1</v></c>"
        "<c r=\"G1\" t=\"b\"><v>0</v></c>"
        "<c r=\"H1\" t=\"e\"><v>#DIV/0!</v></c>"
        "<c r=\"I1\" t=\"d\"><v>2024-01-28T12:00:00Z</v></c>"
        "<c r=\"J1\" s=\"1\"><v>45319</v></c>"
        "<c r=\"K1\" s=\"2\"><v>45319</v></c>"
        "<c r=\"L1\" s=\"3\"><v>0.5</v></c>"
        "<c r=\"M1\" s=\"0\"/>"
        "<c r=\"N1\"><v></v></c>"
        "<c r=\"O1\" t=\"s\"><v>2</v></c>"
        "</row>"
        // a row and cells that do not tell their place follow the ones before
        "<row><c><v>7</v></c><c><v>8</v></c><c r=\"E2\"><v>9</v></c><c><v>10</v></c></row>"
        "<row r=\"5\"><c r=\"B5\"><f>A1*2</f><v>3</v></c><c r=\"C5\"><f>SUM(A1:B1)</f></c>"
        "<c r=\"D5\"><f t=\"shared\" ref=\"D5:D6\" si=\"0\">A$1+B5</f><v>1</v></c></row>"
        "<row r=\"6\"><c r=\"D6\"><f t=\"shared\" si=\"0\"/><v>2</v></c><c r=\"E6\"><f t=\"shared\" si=\"0\"/></c></row>");

    const XTree tree = XlsxParser::loadFromString(package.toString());
    ASSERT_TRUE(tree.isValid()) << tree.error();
    ASSERT_EQ(tree.sheets().size(), 1u);
    const XSheet &sheet = *tree.sheets()[0];
    EXPECT_EQ(sheet.name(), "S");
    EXPECT_EQ(sheet.cells().size(), 22u);

    EXPECT_TRUE(std::get<XNumber>(sheet.at("A1")->value) == 1.5);
    EXPECT_TRUE(std::get<XNumber>(sheet.at("B1")->value) == -2000.0);
    EXPECT_TRUE(std::get<XString>(sheet.at("C1")->value) == "rich "); // the runs joined, the phonetic hint left out
    EXPECT_TRUE(std::get<XString>(sheet.at("D1")->value) == "direct");
    EXPECT_TRUE(std::get<XString>(sheet.at("E1")->value) == "inline");
    EXPECT_TRUE(std::get<bool>(sheet.at("F1")->value));
    EXPECT_FALSE(std::get<bool>(sheet.at("G1")->value));
    EXPECT_TRUE(std::get<XError>(sheet.at("H1")->value).code == "#DIV/0!");
    EXPECT_TRUE(std::get<XDate>(sheet.at("I1")->value).serial == 45319.5);
    EXPECT_TRUE(std::get<XDate>(sheet.at("J1")->value).serial == 45319.0); // a built-in date format
    EXPECT_TRUE(std::get<XNumber>(sheet.at("K1")->value) == 45319.0);      // a number format: a number
    EXPECT_TRUE(std::get<XDate>(sheet.at("L1")->value).serial == 0.5);     // a date format of the workbook's own
    EXPECT_TRUE(sheet.at("M1") == nullptr);
    EXPECT_TRUE(sheet.at("N1") == nullptr);
    EXPECT_TRUE(std::get<XString>(sheet.at("O1")->value) == "a\rb _x0041_");

    EXPECT_EQ(sheet.getString(1, 0), "7");
    EXPECT_EQ(sheet.getString(1, 1), "8");
    EXPECT_EQ(sheet.getString(1, 4), "9");
    EXPECT_EQ(sheet.getString(1, 5), "10");

    EXPECT_EQ(sheet.getFormula(4, 1), "A1*2");
    EXPECT_TRUE(sheet.getNumber(4, 1) == 3.0);
    EXPECT_EQ(sheet.getFormula(4, 2), "SUM(A1:B1)");
    EXPECT_TRUE(std::holds_alternative<XNull>(sheet.at("C5")->value));
    EXPECT_EQ(sheet.getFormula(4, 3), "A$1+B5");
    EXPECT_EQ(sheet.getFormula(5, 3), "A$1+B6"); // one row down
    EXPECT_EQ(sheet.getFormula(5, 4), "B$1+C6"); // one row down, one column right
}

TEST(XlsxParserTests, a_workbook_laid_out_in_another_way_is_read)
{
    // prefixes on every name, the workbook not in xl/, targets counted from the root of the archive
    const std::string type = std::string("Type=\"") + RELS + "/";
    psi::zip::ZTree archive;
    archive.add("_rels/.rels", "<Relationships><Relationship Id=\"rId7\" " + type + "officeDocument\" Target=\"/book/main.xml\"/></Relationships>");
    archive.add("book/main.xml", std::string("<x:workbook xmlns:x=\"urn:main\" xmlns:rel=\"") + RELS + "\"><x:workbookPr date1904=\"true\"/><x:sheets>"
                                     "<x:sheet name=\"One &amp; _x0041_\" sheetId=\"5\" rel:id=\"a\"/>"
                                     "<x:sheet name=\"Chart\" sheetId=\"6\" rel:id=\"c\"/>"
                                     "<x:sheet name=\"Two\" sheetId=\"9\" rel:id=\"b\"/></x:sheets></x:workbook>");
    archive.add("book/_rels/main.xml.rels",
                "<Relationships><Relationship Id=\"b\" " + type + "worksheet\" Target=\"../sheets/second.xml\"/>"
                    "<Relationship Id=\"a\" " + type + "worksheet\" Target=\"/sheets/first.xml\"/>"
                    "<Relationship Id=\"c\" " + type + "chartsheet\" Target=\"chart.xml\"/>"
                    "<Relationship Id=\"s\" " + type + "styles\" Target=\"./look.xml\"/>"
                    "<Relationship Id=\"h\" " + type + "hyperlink\" Target=\"http://example.com/\" TargetMode=\"External\"/></Relationships>");
    archive.add("book/look.xml", "<x:styleSheet xmlns:x=\"urn:main\"><x:cellXfs><x:xf numFmtId=\"0\"/><x:xf numFmtId=\"14\"/></x:cellXfs></x:styleSheet>");
    archive.add("sheets/first.xml", "<x:worksheet xmlns:x=\"urn:main\"><x:sheetData><x:row r=\"2\"><x:c r=\"B2\" t=\"inlineStr\"><x:is><x:t>p</x:t></x:is></x:c>"
                                    "<x:c r=\"C2\" s=\"1\"><x:v>0</x:v></x:c></x:row></x:sheetData>"
                                    "<x:mergeCells><x:mergeCell ref=\"A1:B2\"/><x:mergeCell ref=\"nonsense\"/></x:mergeCells></x:worksheet>");
    archive.add("sheets/second.xml", "<worksheet><sheetData/></worksheet>");

    const XTree tree = XlsxParser::loadFromString(archive.toString());
    ASSERT_TRUE(tree.isValid()) << tree.error();
    // the sheets in the order of the workbook, not of the relationships; the chart sheet has no cells and is left out
    EXPECT_TRUE(tree.getSheetNames() == std::vector<std::string>({"One & A", "Two"}));
    const XSheet &first = *tree.sheets()[0];
    EXPECT_EQ(first.getString(1, 1), "p");
    // the workbook counts its days from 1904
    EXPECT_EQ(first.getString(1, 2), "1904-01-01");
    ASSERT_EQ(first.merges().size(), 1u);
    EXPECT_TRUE(first.merges()[0] == (XSheet::Merge {0, 0, 1, 1}));
    EXPECT_EQ(tree.sheets()[1]->cells().size(), 0u);
}

TEST(XlsxParserTests, what_is_no_workbook_is_refused_with_a_reason)
{
    using namespace std::string_literals;
    EXPECT_EQ(XlsxParser::loadFromFile("xlsx_test_data/no_such_file.xlsx").error(), "cannot open the file");
    EXPECT_EQ(XlsxParser::loadFromString("").error(), "not an xlsx file: not a zip archive: no end record");
    EXPECT_EQ(XlsxParser::loadFromString("just a text").error(), "not an xlsx file: not a zip archive: no end record");
    EXPECT_EQ(XlsxParser::loadFromString("\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1\0\0\0\0"s).error(),
              "not an xlsx file: it is an encrypted workbook or the old binary format (.xls)");

    psi::zip::ZTree other;
    other.add("readme.txt", "an archive, but not a workbook");
    EXPECT_EQ(XlsxParser::loadFromString(other.toString()).error(), "not a workbook: the part xl/workbook.xml is missing");

    Package package;
    package.withSheetPart = false;
    EXPECT_EQ(errorOf(package), "not a workbook: the part xl/worksheets/sheet1.xml is missing");

    const std::vector<std::pair<std::string, std::string>> sheets = {
        {"<worksheet><sheetData></worksheet>", "the part xl/worksheets/sheet1.xml is not xml: line 1, column 23: </worksheet> closes <sheetData>"},
        {"not xml at all", "the part xl/worksheets/sheet1.xml is not xml: line 1, column 1: text before the root element"},
        {"<worksheet/>", "the part xl/worksheets/sheet1.xml is not a sheet"},
        {sheetWith("<row r=\"1\"><c r=\"XFE1\"><v>1</v></c></row>"), "the part xl/worksheets/sheet1.xml has a cell outside a sheet: XFE1"},
        {sheetWith("<row r=\"1\"><c r=\"A1048577\"><v>1</v></c></row>"), "the part xl/worksheets/sheet1.xml has a cell outside a sheet: A1048577"},
        {sheetWith("<row r=\"1048577\"/>"), "the part xl/worksheets/sheet1.xml has a row outside a sheet: 1048577"},
        {sheetWith("<row r=\"0\"/>"), "the part xl/worksheets/sheet1.xml has a row outside a sheet: 0"},
        {sheetWith("<row r=\"x\"/>"), "the part xl/worksheets/sheet1.xml has a row outside a sheet: x"},
        {sheetWith("<row r=\"1048576\"><c><v>1</v></c></row><row><c><v>2</v></c></row>"),
         "the part xl/worksheets/sheet1.xml has a cell outside a sheet"},
        {sheetWith("<row r=\"2\"><c r=\"B2\"><v>abc</v></c></row>"), "the part xl/worksheets/sheet1.xml has a cell that cannot be read: B2"},
        {sheetWith("<row r=\"1\"><c r=\"A1\" t=\"s\"><v>5</v></c></row>"), "the part xl/worksheets/sheet1.xml has a cell that cannot be read: A1"},
        {sheetWith("<row r=\"1\"><c r=\"A1\" t=\"s\"><v>-1</v></c></row>"), "the part xl/worksheets/sheet1.xml has a cell that cannot be read: A1"},
        {sheetWith("<row r=\"1\"><c r=\"A1\" t=\"zzz\"><v>1</v></c></row>"), "the part xl/worksheets/sheet1.xml has a cell that cannot be read: A1"},
    };
    for (const auto &[sheet, error] : sheets) {
        Package bad;
        bad.sheet = sheet;
        EXPECT_EQ(errorOf(bad), error) << sheet;
    }

    Package strings;
    strings.strings = "<sst><si>";
    EXPECT_EQ(errorOf(strings), "the part xl/sharedStrings.xml is not xml: line 1, column 10: the element <si> is not closed");

    // a workbook that lists no sheets, or a sheet without its part
    const std::string type = std::string("Type=\"") + RELS + "/";
    for (const auto &[workbook, error] : std::vector<std::pair<std::string, std::string>> {
             {"<workbook/>", "the workbook has no list of sheets"},
             {"<workbook><sheets/></workbook>", "the workbook has no sheets"},
             {"<other/>", "the part xl/workbook.xml is not a workbook"},
             {std::string("<workbook xmlns:r=\"") + RELS + "\"><sheets><sheet name=\"S\" r:id=\"rId9\"/></sheets></workbook>",
              "the workbook lists a sheet without a name or without its part"},
             {std::string("<workbook xmlns:r=\"") + RELS + "\"><sheets><sheet r:id=\"rId1\"/></sheets></workbook>",
              "the workbook lists a sheet without a name or without its part"},
         }) {
        psi::zip::ZTree archive;
        archive.add("xl/workbook.xml", workbook);
        archive.add("xl/_rels/workbook.xml.rels", "<Relationships><Relationship Id=\"rId1\" " + type + "worksheet\" Target=\"worksheets/sheet1.xml\"/></Relationships>");
        archive.add("xl/worksheets/sheet1.xml", "<worksheet><sheetData/></worksheet>");
        const XTree tree = XlsxParser::loadFromString(archive.toString());
        EXPECT_FALSE(tree.isValid());
        EXPECT_EQ(tree.error(), error) << workbook;
        EXPECT_EQ(tree.sheets().size(), 0u);
    }
}

TEST(XlsxParserTests, damaged_workbooks_never_read_outside)
{
    // The address sanitizer must stay silent whatever the bytes are; what is accepted is a
    // workbook with sheets, and it can be written again.
    XTree tree;
    XSheet *sheet = tree.addSheet("Data");
    sheet->setString(0, 0, "text");
    sheet->setNumber(0, 1, 1.5);
    sheet->setBool(0, 2, true);
    sheet->setDate(1, 0, XDate::fromParts(2024, 1, 28, 12));
    sheet->setFormula(1, 1, "SUM(A1:B1)");
    sheet->set(1, 2, XError {"#N/A"});
    sheet->merge(3, 0, 4, 1);
    tree.addSheet("Second")->setString(5, 5, "more");
    const psi::zip::ZTree archive = psi::zip::ZipParser::loadFromString(tree.toString());
    ASSERT_TRUE(archive.isValid());

    // damage inside the xml of one part
    Random random(77);
    size_t accepted = 0;
    const size_t rounds = 12000;
    for (size_t i = 0; i < rounds; ++i) {
        psi::zip::ZTree damaged;
        const size_t victim = random.below(archive.files().size());
        for (size_t f = 0; f < archive.files().size(); ++f) {
            std::string text = archive.getString(archive.files()[f].name);
            if (f == victim) {
                const size_t changes = 1 + random.below(3);
                for (size_t c = 0; c < changes && !text.empty(); ++c) {
                    const size_t at = random.below(text.size());
                    switch (random.below(4)) {
                    case 0:
                        text[at] = static_cast<char>(random.next());
                        break;
                    case 1:
                        text[at] = "<>&\"'/=:0123456789AZ$ "[random.below(23)];
                        break;
                    case 2:
                        text.erase(at, 1 + random.below(10));
                        break;
                    default:
                        text.insert(at, text.substr(random.below(text.size()), random.below(20)));
                        break;
                    }
                }
            }
            damaged.add(archive.files()[f].name, text);
        }
        const XTree back = XlsxParser::loadFromString(damaged.toString(0));
        if (!back.isValid()) {
            EXPECT_TRUE(!back.error().empty());
            EXPECT_EQ(back.sheets().size(), 0u);
            continue;
        }
        ++accepted;
        EXPECT_TRUE(!back.sheets().empty());
        const XTree again = XlsxParser::loadFromString(back.toString(0));
        EXPECT_TRUE(again.isValid()) << again.error();
        EXPECT_TRUE(same(back, again));
    }
    EXPECT_TRUE(accepted > 0u);
    EXPECT_TRUE(accepted < rounds);

    // damage in the bytes of the file
    const std::string fixture = readFile(FIXTURE);
    ASSERT_TRUE(!fixture.empty());
    for (int i = 0; i < 200; ++i) {
        std::string damaged = fixture;
        for (int c = 0; c < 3; ++c) {
            damaged[random.below(damaged.size())] = static_cast<char>(random.next());
        }
        XlsxParser::loadFromString(damaged);
    }
}
