#include "psi/test/TestHelper.h"
#include "psi/test/psi_mock.h"
#include "psi/test/psi_test.h"

#include "psi/xlsx/XlsxParser.h"
#include "psi/xml/XmlParser.h"

#include "TestTools.h"

#include <limits>
#include <string>
#include <vector>

using namespace psi::xlsx;
using namespace psi::xlsx::test;
using namespace psi::test;

namespace {

/// The text of a part of the workbook as it is written.
std::string part(const XTree &tree, const std::string &name)
{
    const psi::zip::ZTree archive = psi::zip::ZipParser::loadFromString(tree.toString(0));
    return archive.isValid() ? archive.getString(name) : std::string();
}

std::string stylesOf(const XTree &tree)
{
    return part(tree, "xl/styles.xml");
}

std::string sheetOf(const XTree &tree, size_t number = 1)
{
    return part(tree, "xl/worksheets/sheet" + std::to_string(number) + ".xml");
}

bool has(const std::string &text, const std::string &piece)
{
    return text.find(piece) != std::string::npos;
}

size_t countOf(const std::string &text, const std::string &piece)
{
    size_t count = 0;
    for (size_t at = text.find(piece); at != std::string::npos; at = text.find(piece, at + piece.size())) {
        ++count;
    }
    return count;
}

/// The first four cell formats are always there: a style of a test gets the number 4.
const char *const FIXED_FORMATS = "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>"
                                  "<xf numFmtId=\"14\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/>"
                                  "<xf numFmtId=\"22\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/>"
                                  "<xf numFmtId=\"21\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/>";

/// Whether every part of the workbook is xml and the workbook is read back with its values.
bool isReadable(const XTree &tree)
{
    const std::string bytes = tree.toString();
    const psi::zip::ZTree archive = psi::zip::ZipParser::loadFromString(bytes);
    if (!archive.isValid()) {
        return false;
    }
    for (const auto &file : archive.files()) {
        if (!psi::xml::XmlParser::loadFromString(archive.getString(file.name)).isValid()) {
            return false;
        }
    }
    const XTree loaded = XlsxParser::loadFromString(bytes);
    return loaded.isValid() && same(tree, loaded);
}

} // namespace

TEST(XlsxStyleTests, a_fill_is_written_as_a_solid_colour)
{
    XTree tree;
    XSheet *sheet = tree.addSheet("s");
    sheet->setString(0, 0, "grey");
    XStyle style;
    style.fill = XColor {217, 217, 217};
    ASSERT_TRUE(sheet->setStyle(0, 0, style));
    sheet->setNumber(0, 1, 1);
    ASSERT_TRUE(sheet->setFill(0, 1, XColor {0, 128, 255}));
    sheet->setNumber(0, 2, 2);
    ASSERT_TRUE(sheet->setFill(0, 2, XColor {0, 0, 0})); // black is a colour too

    const std::string styles = stylesOf(tree);
    EXPECT_TRUE(has(styles, "<fills count=\"5\"><fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill>"
                            "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FFD9D9D9\"/><bgColor indexed=\"64\"/></patternFill></fill>"
                            "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FF0080FF\"/><bgColor indexed=\"64\"/></patternFill></fill>"
                            "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FF000000\"/><bgColor indexed=\"64\"/></patternFill></fill></fills>"));
    EXPECT_TRUE(has(styles, std::string("<cellXfs count=\"7\">") + FIXED_FORMATS
                                + "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"2\" borderId=\"0\" xfId=\"0\" applyFill=\"1\"/>"
                                  "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"3\" borderId=\"0\" xfId=\"0\" applyFill=\"1\"/>"
                                  "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"4\" borderId=\"0\" xfId=\"0\" applyFill=\"1\"/></cellXfs>"));
    const std::string cells = sheetOf(tree);
    EXPECT_TRUE(has(cells, "<c r=\"A1\" s=\"4\" t=\"s\"><v>0</v></c><c r=\"B1\" s=\"5\"><v>1</v></c><c r=\"C1\" s=\"6\"><v>2</v></c>"));
    EXPECT_TRUE(isReadable(tree));
}

TEST(XlsxStyleTests, a_font_is_written_with_its_name_size_bold_and_italic)
{
    XTree tree;
    XSheet *sheet = tree.addSheet("s");
    ASSERT_TRUE(sheet->setFont(0, 0, XFont {"Arial", 0, false, false}));
    ASSERT_TRUE(sheet->setFont(0, 1, XFont {"", 14.5, false, false}));
    ASSERT_TRUE(sheet->setFont(0, 2, XFont {"", 0, true, false}));
    ASSERT_TRUE(sheet->setFont(0, 3, XFont {"", 0, false, true}));
    ASSERT_TRUE(sheet->setFont(0, 4, XFont {"Times New Roman", 9, true, true}));
    // the font of the workbook said in full is no new font
    ASSERT_TRUE(sheet->setFont(0, 5, XFont {"Calibri", 11, false, true}));

    const std::string styles = stylesOf(tree);
    EXPECT_TRUE(has(styles, "<fonts count=\"6\"><font><sz val=\"11\"/><name val=\"Calibri\"/></font>"
                            "<font><sz val=\"11\"/><name val=\"Arial\"/></font>"
                            "<font><sz val=\"14.5\"/><name val=\"Calibri\"/></font>"
                            "<font><b/><sz val=\"11\"/><name val=\"Calibri\"/></font>"
                            "<font><i/><sz val=\"11\"/><name val=\"Calibri\"/></font>"
                            "<font><b/><i/><sz val=\"9\"/><name val=\"Times New Roman\"/></font></fonts>"));
    EXPECT_TRUE(has(styles, "<xf numFmtId=\"0\" fontId=\"5\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyFont=\"1\"/></cellXfs>"));
    EXPECT_TRUE(has(styles, "<cellXfs count=\"9\">"));
    EXPECT_TRUE(has(sheetOf(tree), "<c r=\"A1\" s=\"4\"/><c r=\"B1\" s=\"5\"/><c r=\"C1\" s=\"6\"/><c r=\"D1\" s=\"7\"/><c r=\"E1\" s=\"8\"/><c r=\"F1\" s=\"7\"/>"));
    EXPECT_TRUE(isReadable(tree));
}

TEST(XlsxStyleTests, every_side_of_a_border_has_its_own_line)
{
    XTree tree;
    XSheet *sheet = tree.addSheet("s");
    ASSERT_TRUE(sheet->setBorder(0, 0, XBorder {XBorderLine::THIN, XBorderLine::NONE, XBorderLine::NONE, XBorderLine::NONE}));
    ASSERT_TRUE(sheet->setBorder(0, 1, XBorder {XBorderLine::NONE, XBorderLine::DOUBLE, XBorderLine::NONE, XBorderLine::NONE}));
    ASSERT_TRUE(sheet->setBorder(0, 2, XBorder {XBorderLine::NONE, XBorderLine::NONE, XBorderLine::THIN, XBorderLine::NONE}));
    ASSERT_TRUE(sheet->setBorder(0, 3, XBorder {XBorderLine::NONE, XBorderLine::NONE, XBorderLine::NONE, XBorderLine::DOUBLE}));
    ASSERT_TRUE(sheet->setBorder(0, 4, XBorder::all(XBorderLine::THIN)));
    ASSERT_TRUE(sheet->setBorder(0, 5, XBorder {XBorderLine::DOUBLE, XBorderLine::THIN, XBorderLine::DOUBLE, XBorderLine::THIN}));

    const std::string thin = " style=\"thin\"><color auto=\"1\"/></";
    const std::string twice = " style=\"double\"><color auto=\"1\"/></";
    const std::string styles = stylesOf(tree);
    EXPECT_TRUE(has(styles, "<borders count=\"7\"><border><left/><right/><top/><bottom/><diagonal/></border>"
                            "<border><left" + thin + "left><right/><top/><bottom/><diagonal/></border>"
                            "<border><left/><right" + twice + "right><top/><bottom/><diagonal/></border>"
                            "<border><left/><right/><top" + thin + "top><bottom/><diagonal/></border>"
                            "<border><left/><right/><top/><bottom" + twice + "bottom><diagonal/></border>"
                            "<border><left" + thin + "left><right" + thin + "right><top" + thin + "top><bottom" + thin + "bottom><diagonal/></border>"
                            "<border><left" + twice + "left><right" + thin + "right><top" + twice + "top><bottom" + thin + "bottom><diagonal/></border>"
                            "</borders>"));
    EXPECT_TRUE(has(styles, "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"6\" xfId=\"0\" applyBorder=\"1\"/></cellXfs>"));
    EXPECT_TRUE(has(sheetOf(tree), "<c r=\"F1\" s=\"9\"/>"));
    EXPECT_TRUE(isReadable(tree));
}

TEST(XlsxStyleTests, an_alignment_is_written_with_its_place_rotation_and_wrap)
{
    XTree tree;
    XSheet *sheet = tree.addSheet("s");
    ASSERT_TRUE(sheet->setAlignment(0, 0, XAlignment {XHorizontal::LEFT, XVertical::BOTTOM, 0, false}));
    ASSERT_TRUE(sheet->setAlignment(0, 1, XAlignment {XHorizontal::CENTER, XVertical::BOTTOM, 0, false}));
    ASSERT_TRUE(sheet->setAlignment(0, 2, XAlignment {XHorizontal::GENERAL, XVertical::CENTER, 0, false}));
    ASSERT_TRUE(sheet->setAlignment(0, 3, XAlignment {XHorizontal::GENERAL, XVertical::BOTTOM, 90, false}));
    ASSERT_TRUE(sheet->setAlignment(0, 4, XAlignment {XHorizontal::GENERAL, XVertical::BOTTOM, 45, false}));
    ASSERT_TRUE(sheet->setAlignment(0, 5, XAlignment {XHorizontal::GENERAL, XVertical::BOTTOM, 0, true}));
    ASSERT_TRUE(sheet->setAlignment(0, 6, XAlignment {XHorizontal::CENTER, XVertical::CENTER, 90, true}));
    ASSERT_TRUE(sheet->setAlignment(0, 7, XAlignment {XHorizontal::RIGHT, XVertical::TOP, 0, false}));

    const std::string open = "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyAlignment=\"1\"><alignment";
    const std::string styles = stylesOf(tree);
    EXPECT_TRUE(has(styles, std::string("<cellXfs count=\"12\">") + FIXED_FORMATS
                                + open + " horizontal=\"left\"/></xf>"
                                + open + " horizontal=\"center\"/></xf>"
                                + open + " vertical=\"center\"/></xf>"
                                + open + " textRotation=\"90\"/></xf>"
                                + open + " textRotation=\"45\"/></xf>"
                                + open + " wrapText=\"1\"/></xf>"
                                + open + " horizontal=\"center\" vertical=\"center\" textRotation=\"90\" wrapText=\"1\"/></xf>"
                                + open + " horizontal=\"right\" vertical=\"top\"/></xf></cellXfs>"));
    EXPECT_TRUE(isReadable(tree));
}

TEST(XlsxStyleTests, a_number_format_is_written_as_its_text)
{
    XTree tree;
    XSheet *sheet = tree.addSheet("s");
    sheet->setNumber(0, 0, 1.25);
    ASSERT_TRUE(sheet->setNumberFormat(0, 0, "0.0"));
    sheet->setNumber(0, 1, 1.25);
    ASSERT_TRUE(sheet->setNumberFormat(0, 1, "0.00")); // a format every program knows by its number
    sheet->setNumber(0, 2, 1.25);
    ASSERT_TRUE(sheet->setNumberFormat(0, 2, "0.0 \"kg\" <&>"));
    sheet->setNumber(0, 3, 2.5);
    ASSERT_TRUE(sheet->setNumberFormat(0, 3, "0.0")); // the same format again

    const std::string styles = stylesOf(tree);
    EXPECT_TRUE(has(styles, "<numFmts count=\"2\"><numFmt numFmtId=\"164\" formatCode=\"0.0\"/>"
                            "<numFmt numFmtId=\"165\" formatCode=\"0.0 &quot;kg&quot; &lt;&amp;&gt;\"/></numFmts><fonts"));
    EXPECT_TRUE(has(styles, std::string("<cellXfs count=\"7\">") + FIXED_FORMATS
                                + "<xf numFmtId=\"164\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/>"
                                  "<xf numFmtId=\"2\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/>"
                                  "<xf numFmtId=\"165\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/></cellXfs>"));
    EXPECT_TRUE(has(sheetOf(tree), "<c r=\"A1\" s=\"4\"><v>1.25</v></c><c r=\"B1\" s=\"5\"><v>1.25</v></c><c r=\"C1\" s=\"6\"><v>1.25</v></c>"
                                   "<c r=\"D1\" s=\"4\"><v>2.5</v></c>"));
    // the number itself is not rounded by its format
    const XTree loaded = XlsxParser::loadFromString(tree.toString());
    ASSERT_TRUE(loaded.isValid()) << loaded.error();
    EXPECT_EQ(loaded.sheet(size_t(0))->getNumber(0, 0), 1.25);
    EXPECT_TRUE(isReadable(tree));
}

TEST(XlsxStyleTests, a_date_keeps_the_format_of_a_date_unless_its_style_has_one)
{
    XTree tree;
    XSheet *sheet = tree.addSheet("s");
    const XDate day = XDate::fromParts(2024, 1, 28);
    const XDate moment = XDate::fromParts(2024, 1, 28, 12, 7, 30);
    sheet->setDate(0, 0, day); // plain
    sheet->setDate(0, 1, day); // with a fill: still shown as a date
    ASSERT_TRUE(sheet->setFill(0, 1, XColor {255, 0, 0}));
    sheet->setDate(0, 2, moment);
    ASSERT_TRUE(sheet->setFill(0, 2, XColor {255, 0, 0}));
    sheet->setDate(0, 3, XDate {0.5});
    ASSERT_TRUE(sheet->setFill(0, 3, XColor {255, 0, 0}));
    sheet->setDate(0, 4, day); // its own format comes first
    ASSERT_TRUE(sheet->setNumberFormat(0, 4, "yyyy-mm"));
    sheet->setNumber(0, 5, 7); // the same fill on a number: another cell format
    ASSERT_TRUE(sheet->setFill(0, 5, XColor {255, 0, 0}));

    const std::string styles = stylesOf(tree);
    EXPECT_TRUE(has(styles, "<numFmts count=\"1\"><numFmt numFmtId=\"164\" formatCode=\"yyyy-mm\"/></numFmts>"));
    EXPECT_TRUE(has(styles, std::string("<cellXfs count=\"9\">") + FIXED_FORMATS
                                + "<xf numFmtId=\"14\" fontId=\"0\" fillId=\"2\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\" applyFill=\"1\"/>"
                                  "<xf numFmtId=\"22\" fontId=\"0\" fillId=\"2\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\" applyFill=\"1\"/>"
                                  "<xf numFmtId=\"21\" fontId=\"0\" fillId=\"2\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\" applyFill=\"1\"/>"
                                  "<xf numFmtId=\"164\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/>"
                                  "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"2\" borderId=\"0\" xfId=\"0\" applyFill=\"1\"/></cellXfs>"));
    const std::string cells = sheetOf(tree);
    EXPECT_TRUE(has(cells, "<c r=\"A1\" s=\"1\"><v>45319</v></c><c r=\"B1\" s=\"4\"><v>45319</v></c><c r=\"C1\" s=\"5\">"));
    EXPECT_TRUE(has(cells, "<c r=\"D1\" s=\"6\"><v>0.5</v></c><c r=\"E1\" s=\"7\"><v>45319</v></c><c r=\"F1\" s=\"8\"><v>7</v></c>"));

    // read back, all of them are dates: the format of the cell tells
    const XTree loaded = XlsxParser::loadFromString(tree.toString());
    ASSERT_TRUE(loaded.isValid()) << loaded.error();
    EXPECT_TRUE(same(tree, loaded));
}

TEST(XlsxStyleTests, equal_styles_are_written_once)
{
    XStyle header;
    header.fill = XColor {153, 153, 153};
    header.font.bold = true;
    header.border = XBorder::all(XBorderLine::THIN);
    header.alignment.horizontal = XHorizontal::CENTER;
    XStyle value;
    value.border = XBorder::all(XBorderLine::THIN);
    value.numberFormat = "0.0";
    XStyle marked = value;
    marked.fill = XColor {0, 255, 0};

    XTree tree;
    for (const char *name : {"first", "second"}) {
        XSheet *sheet = tree.addSheet(name);
        for (uint32_t column = 0; column < 20; ++column) {
            sheet->setString(0, column, "h");
            // built anew for every cell, as a program does that makes a report
            XStyle again;
            again.fill = XColor {153, 153, 153};
            again.font.bold = true;
            again.border = XBorder::all(XBorderLine::THIN);
            again.alignment.horizontal = XHorizontal::CENTER;
            ASSERT_TRUE(sheet->setStyle(0, column, again));
        }
        for (uint32_t row = 1; row <= 500; ++row) {
            for (uint32_t column = 0; column < 20; ++column) {
                sheet->setNumber(row, column, row * 0.5);
                ASSERT_TRUE(sheet->setStyle(row, column, (row + column) % 7 == 0 ? marked : value));
            }
        }
        EXPECT_EQ(sheet->styles().size(), 3u);
        EXPECT_EQ(sheet->styledCells().size(), 501u * 20u);
        EXPECT_TRUE(*sheet->style(0, 3) == header);
    }

    const std::string styles = stylesOf(tree);
    EXPECT_TRUE(has(styles, "<numFmts count=\"1\">"));
    EXPECT_TRUE(has(styles, "<fonts count=\"2\">"));
    EXPECT_TRUE(has(styles, "<fills count=\"4\">"));
    EXPECT_TRUE(has(styles, "<borders count=\"2\">"));
    EXPECT_TRUE(has(styles, "<cellXfs count=\"7\">"));
    EXPECT_EQ(countOf(styles, "<xf "), 8u); // with the one of <cellStyleXfs>
    EXPECT_TRUE(styles.size() < 2500u);
    // both sheets use the same numbers
    for (size_t number = 1; number <= 2; ++number) {
        const std::string cells = sheetOf(tree, number);
        EXPECT_EQ(countOf(cells, " s=\"4\""), 20u);
        EXPECT_EQ(countOf(cells, " s=\"5\"") + countOf(cells, " s=\"6\""), 500u * 20u);
        EXPECT_EQ(countOf(cells, " s=\""), 501u * 20u);
    }
    EXPECT_TRUE(isReadable(tree));
}

TEST(XlsxStyleTests, a_cell_without_a_value_has_its_style_written)
{
    XTree tree;
    XSheet *sheet = tree.addSheet("s");
    XStyle boxed;
    boxed.fill = XColor {217, 217, 217};
    boxed.border = XBorder::all(XBorderLine::THIN);

    // a merged area B2:D3 with a text in its first cell and a border around every cell of it
    sheet->setString(1, 1, "title");
    ASSERT_TRUE(sheet->merge(1, 1, 2, 3));
    ASSERT_TRUE(sheet->setStyle(1, 1, 2, 3, boxed));
    // and a cell that stands alone, far behind the values
    ASSERT_TRUE(sheet->setStyle(9, 6, boxed));

    // a style makes no cell: the cells are those that hold something
    EXPECT_EQ(sheet->cells().size(), 1u);
    EXPECT_TRUE(sheet->isEmpty(1, 2));
    EXPECT_TRUE(sheet->at(1, 2) == nullptr);
    EXPECT_EQ(sheet->rowCount(), 2u);
    EXPECT_EQ(sheet->columnCount(), 2u);
    EXPECT_EQ(sheet->styledCells().size(), 7u);
    ASSERT_TRUE(sheet->style(2, 3) != nullptr);
    EXPECT_TRUE(*sheet->style(2, 3) == boxed);
    EXPECT_TRUE(sheet->style(3, 3) == nullptr);

    const std::string cells = sheetOf(tree);
    EXPECT_TRUE(has(cells, "<dimension ref=\"A1:G10\"/>"));
    EXPECT_TRUE(has(cells, "<sheetData><row r=\"2\"><c r=\"B2\" s=\"4\" t=\"s\"><v>0</v></c><c r=\"C2\" s=\"4\"/><c r=\"D2\" s=\"4\"/></row>"
                           "<row r=\"3\"><c r=\"B3\" s=\"4\"/><c r=\"C3\" s=\"4\"/><c r=\"D3\" s=\"4\"/></row>"
                           "<row r=\"10\"><c r=\"G10\" s=\"4\"/></row></sheetData>"
                           "<mergeCells count=\"1\"><mergeCell ref=\"B2:D3\"/></mergeCells>"));
    EXPECT_TRUE(isReadable(tree));

    // a sheet with styles alone
    XTree bare;
    ASSERT_TRUE(bare.addSheet("s")->setStyle(0, 2, boxed));
    EXPECT_TRUE(has(sheetOf(bare), "<dimension ref=\"A1:C1\"/><sheetData><row r=\"1\"><c r=\"C1\" s=\"4\"/></row></sheetData></worksheet>"));
    EXPECT_TRUE(isReadable(bare));
}

TEST(XlsxStyleTests, cells_with_values_and_cells_with_styles_are_written_in_their_order)
{
    XTree tree;
    XSheet *sheet = tree.addSheet("s");
    XStyle red;
    red.fill = XColor {255, 0, 0};
    sheet->setNumber(0, 1, 1); // B1, value alone
    sheet->setNumber(0, 3, 2); // D1, value and style
    sheet->setNumber(2, 0, 3); // A3, value alone
    ASSERT_TRUE(sheet->setStyle(0, 0, red)); // A1, style alone, before the values
    ASSERT_TRUE(sheet->setStyle(0, 2, red)); // C1, between them
    ASSERT_TRUE(sheet->setStyle(0, 3, red));
    ASSERT_TRUE(sheet->setStyle(0, 4, red)); // E1, behind them
    ASSERT_TRUE(sheet->setStyle(1, 5, red)); // F2, a row without values
    ASSERT_TRUE(sheet->setStyle(2, 1, red)); // B3

    EXPECT_TRUE(has(sheetOf(tree), "<sheetData><row r=\"1\"><c r=\"A1\" s=\"4\"/><c r=\"B1\"><v>1</v></c><c r=\"C1\" s=\"4\"/>"
                                   "<c r=\"D1\" s=\"4\"><v>2</v></c><c r=\"E1\" s=\"4\"/></row>"
                                   "<row r=\"2\"><c r=\"F2\" s=\"4\"/></row>"
                                   "<row r=\"3\"><c r=\"A3\"><v>3</v></c><c r=\"B3\" s=\"4\"/></row></sheetData>"));
    EXPECT_TRUE(isReadable(tree));
}

TEST(XlsxStyleTests, one_part_of_a_style_is_changed_and_the_rest_stays)
{
    XTree tree;
    XSheet *sheet = tree.addSheet("s");
    ASSERT_TRUE(sheet->setBorder(0, 0, XBorder::all(XBorderLine::THIN)));
    ASSERT_TRUE(sheet->setFill(0, 0, XColor {1, 2, 3}));
    ASSERT_TRUE(sheet->setFont(0, 0, XFont {"Arial", 12, true, true}));
    ASSERT_TRUE(sheet->setAlignment(0, 0, XAlignment {XHorizontal::CENTER, XVertical::CENTER, 90, true}));
    ASSERT_TRUE(sheet->setNumberFormat(0, 0, "0.00"));

    XStyle whole;
    whole.fill = XColor {1, 2, 3};
    whole.font = XFont {"Arial", 12, true, true};
    whole.border = XBorder::all(XBorderLine::THIN);
    whole.alignment = XAlignment {XHorizontal::CENTER, XVertical::CENTER, 90, true};
    whole.numberFormat = "0.00";
    ASSERT_TRUE(sheet->style(0, 0) != nullptr);
    EXPECT_TRUE(*sheet->style(0, 0) == whole);

    // one cell format is written for the cell, not one for every step that led to it
    const std::string styles = stylesOf(tree);
    EXPECT_TRUE(has(styles, "<cellXfs count=\"5\">"));
    EXPECT_TRUE(has(styles, "<xf numFmtId=\"2\" fontId=\"1\" fillId=\"2\" borderId=\"1\" xfId=\"0\" applyNumberFormat=\"1\" applyFont=\"1\" applyFill=\"1\""
                            " applyBorder=\"1\" applyAlignment=\"1\"><alignment horizontal=\"center\" vertical=\"center\" textRotation=\"90\""
                            " wrapText=\"1\"/></xf></cellXfs>"));

    // the value of a cell and its style do not touch each other
    sheet->setNumber(0, 0, 5);
    EXPECT_TRUE(*sheet->style(0, 0) == whole);
    sheet->set(0, 0, XNull {});
    EXPECT_TRUE(sheet->isEmpty(0, 0));
    EXPECT_TRUE(*sheet->style(0, 0) == whole);
    sheet->setNumber(0, 0, 5);
    EXPECT_TRUE(sheet->remove(0, 0));
    EXPECT_TRUE(*sheet->style(0, 0) == whole);

    sheet->setNumber(0, 0, 5);
    EXPECT_TRUE(sheet->removeStyle(0, 0));
    EXPECT_FALSE(sheet->removeStyle(0, 0));
    EXPECT_TRUE(sheet->style(0, 0) == nullptr);
    EXPECT_EQ(sheet->getNumber(0, 0), 5.0);
    EXPECT_TRUE(has(stylesOf(tree), "<cellXfs count=\"4\">"));

    // an unchanged style makes cells plain
    ASSERT_TRUE(sheet->setStyle(0, 0, 3, 3, whole));
    EXPECT_EQ(sheet->styledCells().size(), 16u);
    ASSERT_TRUE(sheet->setStyle(1, 1, 2, 2, XStyle {}));
    EXPECT_EQ(sheet->styledCells().size(), 12u);
    EXPECT_TRUE(sheet->style(1, 1) == nullptr);
    EXPECT_TRUE(sheet->style(1, 0) != nullptr);
    EXPECT_TRUE(sheet->style(3, 3) != nullptr);
}

TEST(XlsxStyleTests, formatting_is_no_part_of_a_cell)
{
    XTree tree;
    XSheet *sheet = tree.addSheet("s");
    sheet->setNumber(0, 0, 1);
    sheet->setNumber(0, 1, 1);
    ASSERT_TRUE(sheet->setFill(0, 1, XColor {255, 0, 0}));
    EXPECT_TRUE(*sheet->at(0, 0) == *sheet->at(0, 1));

    // it is written but not read: what comes back has the same cells and none of the formatting
    sheet->setColumnWidth(0, 20);
    sheet->setRowHeight(0, 30);
    sheet->freeze("B2");
    const XTree loaded = XlsxParser::loadFromString(tree.toString());
    ASSERT_TRUE(loaded.isValid()) << loaded.error();
    EXPECT_TRUE(same(tree, loaded));
    const XSheet *back = loaded.sheet(size_t(0));
    EXPECT_TRUE(back->style(0, 1) == nullptr);
    EXPECT_TRUE(back->styledCells().empty());
    EXPECT_TRUE(back->columnWidths().empty());
    EXPECT_TRUE(back->rowHeights().empty());
    EXPECT_TRUE(back->frozen() == XSheet::Place(0, 0));
}

TEST(XlsxStyleTests, a_style_that_cannot_be_written_is_refused)
{
    XTree tree;
    XSheet *sheet = tree.addSheet("s");
    XStyle style;
    style.fill = XColor {1, 2, 3};
    EXPECT_FALSE(sheet->setStyle(XSheet::MAX_ROWS, 0, style));
    EXPECT_FALSE(sheet->setStyle(0, XSheet::MAX_COLUMNS, style));
    EXPECT_FALSE(sheet->setStyle(2, 0, 1, 0, style)); // corners the wrong way round
    EXPECT_FALSE(sheet->setStyle(0, 2, 0, 1, style));
    EXPECT_FALSE(sheet->setFill(XSheet::MAX_ROWS, 0, XColor {}));
    EXPECT_TRUE(sheet->setStyle(XSheet::MAX_ROWS - 1, XSheet::MAX_COLUMNS - 1, style));

    EXPECT_FALSE(sheet->setAlignment(0, 0, XAlignment {XHorizontal::GENERAL, XVertical::BOTTOM, 91, false}));
    EXPECT_TRUE(sheet->setAlignment(0, 0, XAlignment {XHorizontal::GENERAL, XVertical::BOTTOM, 90, false}));
    EXPECT_FALSE(sheet->setAlignment(0, 0, XAlignment {static_cast<XHorizontal>(9), XVertical::BOTTOM, 0, false}));
    EXPECT_FALSE(sheet->setAlignment(0, 0, XAlignment {XHorizontal::GENERAL, static_cast<XVertical>(9), 0, false}));
    EXPECT_FALSE(sheet->setBorder(0, 0, XBorder {XBorderLine::NONE, static_cast<XBorderLine>(9), XBorderLine::NONE, XBorderLine::NONE}));
    EXPECT_FALSE(sheet->setFont(0, 0, XFont {"", -1, false, false}));
    EXPECT_FALSE(sheet->setFont(0, 0, XFont {"", 410, false, false}));
    EXPECT_FALSE(sheet->setFont(0, 0, XFont {"", std::numeric_limits<double>::quiet_NaN(), false, false}));
    EXPECT_FALSE(sheet->setFont(0, 0, XFont {"", std::numeric_limits<double>::infinity(), false, false}));
    EXPECT_TRUE(sheet->setFont(0, 0, XFont {"", 409, false, false}));
    // what was refused changed nothing
    EXPECT_TRUE(sheet->style(0, 0)->alignment.rotation == 90);
    EXPECT_EQ(sheet->styledCells().size(), 2u);
    EXPECT_TRUE(isReadable(tree));
}

TEST(XlsxStyleTests, columns_have_widths)
{
    XTree tree;
    XSheet *sheet = tree.addSheet("s");
    EXPECT_EQ(sheet->columnWidth(1), 0.0);
    ASSERT_TRUE(sheet->setColumnWidth(0, 15));
    ASSERT_TRUE(sheet->setColumnWidth(1, 20));
    // next to each other with one width: one range
    for (uint32_t column = 3; column < 9; ++column) {
        ASSERT_TRUE(sheet->setColumnWidth(column, 4));
    }
    ASSERT_TRUE(sheet->setColumnWidth(10, 4)); // the same width, not next to them
    ASSERT_TRUE(sheet->setColumnWidth(11, 8.43));
    ASSERT_TRUE(sheet->setColumnWidth(XSheet::MAX_COLUMNS - 1, 255));
    EXPECT_EQ(sheet->columnWidth(1), 20.0);
    EXPECT_EQ(sheet->columnWidths().size(), 11u);

    EXPECT_FALSE(sheet->setColumnWidth(XSheet::MAX_COLUMNS, 10));
    EXPECT_FALSE(sheet->setColumnWidth(2, -1));
    EXPECT_FALSE(sheet->setColumnWidth(2, 255.5));
    EXPECT_FALSE(sheet->setColumnWidth(2, std::numeric_limits<double>::quiet_NaN()));
    EXPECT_EQ(sheet->columnWidth(2), 0.0);

    // between the size of the sheet and its rows
    EXPECT_TRUE(has(sheetOf(tree), "<dimension ref=\"A1\"/><cols><col min=\"1\" max=\"1\" width=\"15\" customWidth=\"1\"/>"
                                   "<col min=\"2\" max=\"2\" width=\"20\" customWidth=\"1\"/>"
                                   "<col min=\"4\" max=\"9\" width=\"4\" customWidth=\"1\"/>"
                                   "<col min=\"11\" max=\"11\" width=\"4\" customWidth=\"1\"/>"
                                   "<col min=\"12\" max=\"12\" width=\"8.43\" customWidth=\"1\"/>"
                                   "<col min=\"16384\" max=\"16384\" width=\"255\" customWidth=\"1\"/></cols><sheetData/>"));
    EXPECT_TRUE(isReadable(tree));

    // 0 takes a width away
    ASSERT_TRUE(sheet->setColumnWidth(1, 0));
    EXPECT_EQ(sheet->columnWidth(1), 0.0);
    EXPECT_EQ(sheet->columnWidths().size(), 10u);
}

TEST(XlsxStyleTests, rows_have_heights)
{
    XTree tree;
    XSheet *sheet = tree.addSheet("s");
    sheet->setNumber(1, 0, 1);
    sheet->setNumber(4, 1, 2);
    EXPECT_EQ(sheet->rowHeight(4), 0.0);
    ASSERT_TRUE(sheet->setRowHeight(0, 12.75)); // before the cells, a row without any
    ASSERT_TRUE(sheet->setRowHeight(4, 40));    // a row with a cell
    ASSERT_TRUE(sheet->setRowHeight(7, 409));   // behind the cells
    EXPECT_EQ(sheet->rowHeight(4), 40.0);
    EXPECT_EQ(sheet->rowHeights().size(), 3u);

    EXPECT_FALSE(sheet->setRowHeight(XSheet::MAX_ROWS, 10));
    EXPECT_FALSE(sheet->setRowHeight(2, -1));
    EXPECT_FALSE(sheet->setRowHeight(2, 409.5));
    EXPECT_FALSE(sheet->setRowHeight(2, std::numeric_limits<double>::infinity()));

    EXPECT_TRUE(has(sheetOf(tree), "<sheetData><row r=\"1\" ht=\"12.75\" customHeight=\"1\"/><row r=\"2\"><c r=\"A2\"><v>1</v></c></row>"
                                   "<row r=\"5\" ht=\"40\" customHeight=\"1\"><c r=\"B5\"><v>2</v></c></row>"
                                   "<row r=\"8\" ht=\"409\" customHeight=\"1\"/></sheetData>"));
    EXPECT_TRUE(isReadable(tree));

    ASSERT_TRUE(sheet->setRowHeight(4, 0));
    EXPECT_EQ(sheet->rowHeight(4), 0.0);
    EXPECT_TRUE(has(sheetOf(tree), "<row r=\"5\"><c r=\"B5\">"));

    // a sheet with a height alone
    XTree bare;
    ASSERT_TRUE(bare.addSheet("s")->setRowHeight(4, 40));
    EXPECT_TRUE(has(sheetOf(bare), "<dimension ref=\"A1\"/><sheetData><row r=\"5\" ht=\"40\" customHeight=\"1\"/></sheetData></worksheet>"));
    EXPECT_TRUE(isReadable(bare));
}

TEST(XlsxStyleTests, rows_and_columns_are_frozen_by_the_first_cell_that_scrolls)
{
    const auto viewOf = [](const char *ref) {
        XTree tree;
        XSheet *sheet = tree.addSheet("s");
        sheet->setNumber(0, 0, 1);
        EXPECT_TRUE(sheet->freeze(ref));
        EXPECT_TRUE(isReadable(tree));
        const std::string cells = sheetOf(tree);
        const size_t from = cells.find("<sheetViews>");
        const size_t to = cells.find("</sheetViews>");
        return from == std::string::npos || to == std::string::npos ? std::string() : cells.substr(from, to - from);
    };

    // rows and columns
    EXPECT_EQ(viewOf("B6"), "<sheetViews><sheetView workbookViewId=\"0\">"
                            "<pane xSplit=\"1\" ySplit=\"5\" topLeftCell=\"B6\" activePane=\"bottomRight\" state=\"frozen\"/>"
                            "<selection pane=\"topRight\"/><selection pane=\"bottomLeft\"/><selection pane=\"bottomRight\"/></sheetView>");
    EXPECT_EQ(viewOf("C6"), "<sheetViews><sheetView workbookViewId=\"0\">"
                            "<pane xSplit=\"2\" ySplit=\"5\" topLeftCell=\"C6\" activePane=\"bottomRight\" state=\"frozen\"/>"
                            "<selection pane=\"topRight\"/><selection pane=\"bottomLeft\"/><selection pane=\"bottomRight\"/></sheetView>");
    // rows alone
    EXPECT_EQ(viewOf("A6"), "<sheetViews><sheetView workbookViewId=\"0\">"
                            "<pane ySplit=\"5\" topLeftCell=\"A6\" activePane=\"bottomLeft\" state=\"frozen\"/>"
                            "<selection pane=\"bottomLeft\"/></sheetView>");
    // columns alone
    EXPECT_EQ(viewOf("B1"), "<sheetViews><sheetView workbookViewId=\"0\">"
                            "<pane xSplit=\"1\" topLeftCell=\"B1\" activePane=\"topRight\" state=\"frozen\"/>"
                            "<selection pane=\"topRight\"/></sheetView>");
    // nothing
    EXPECT_EQ(viewOf("A1"), "");

    XTree tree;
    XSheet *first = tree.addSheet("first");
    XSheet *second = tree.addSheet("second");
    EXPECT_TRUE(first->frozen() == XSheet::Place(0, 0));
    // without a freeze the workbook has no views at all
    EXPECT_FALSE(has(part(tree, "xl/workbook.xml"), "bookViews"));

    ASSERT_TRUE(second->freeze(5, 1));
    EXPECT_TRUE(second->frozen() == XSheet::Place(5, 1));
    EXPECT_FALSE(second->freeze("6B"));
    EXPECT_FALSE(second->freeze(""));
    EXPECT_FALSE(second->freeze(XSheet::MAX_ROWS, 0));
    EXPECT_FALSE(second->freeze(0, XSheet::MAX_COLUMNS));
    EXPECT_TRUE(second->frozen() == XSheet::Place(5, 1));

    // the view of a sheet needs a view of the workbook, before the sheets
    const std::string workbook = part(tree, "xl/workbook.xml");
    EXPECT_TRUE(has(workbook, "<bookViews><workbookView/></bookViews><sheets>"));
    // between the size of the sheet and its columns
    ASSERT_TRUE(second->setColumnWidth(0, 15));
    EXPECT_TRUE(has(sheetOf(tree, 2), "<dimension ref=\"A1\"/><sheetViews>"));
    EXPECT_TRUE(has(sheetOf(tree, 2), "</sheetViews><cols>"));
    EXPECT_FALSE(has(sheetOf(tree, 1), "sheetViews"));
    EXPECT_TRUE(isReadable(tree));

    ASSERT_TRUE(second->freeze("A1"));
    EXPECT_FALSE(has(part(tree, "xl/workbook.xml"), "bookViews"));
}

TEST(XlsxStyleTests, clear_takes_the_formatting_away)
{
    XTree tree;
    XSheet *sheet = tree.addSheet("s");
    sheet->setNumber(0, 0, 1);
    sheet->setFill(0, 0, XColor {1, 2, 3});
    sheet->setColumnWidth(0, 10);
    sheet->setRowHeight(0, 10);
    sheet->freeze("B2");
    const std::string plain = [] {
        XTree other;
        other.addSheet("s");
        return other.toString();
    }();
    EXPECT_TRUE(tree.toString() != plain);

    sheet->clear();
    EXPECT_TRUE(sheet->styles().empty());
    EXPECT_TRUE(sheet->styledCells().empty());
    EXPECT_TRUE(sheet->columnWidths().empty());
    EXPECT_TRUE(sheet->rowHeights().empty());
    EXPECT_TRUE(sheet->frozen() == XSheet::Place(0, 0));
    EXPECT_TRUE(tree.toString() == plain);
}

// The sheet of a report as a program makes it: headers turned by 90 degrees, a frozen head,
// narrow columns, a double line around a block, values with one decimal on colours.
TEST(XlsxStyleTests, a_report_with_everything_at_once_is_written_and_read_back)
{
    XTree tree;
    XSheet *sheet = tree.addSheet("Total");
    XStyle base;
    base.alignment = XAlignment {XHorizontal::CENTER, XVertical::CENTER, 0, true};
    base.border = XBorder::all(XBorderLine::THIN);

    ASSERT_TRUE(sheet->setRowHeight(4, 40));
    ASSERT_TRUE(sheet->freeze("C6"));
    ASSERT_TRUE(sheet->setColumnWidth(0, 15));
    ASSERT_TRUE(sheet->setColumnWidth(1, 20));
    for (uint32_t column = 2; column < 8; ++column) {
        ASSERT_TRUE(sheet->setColumnWidth(column, 4));
        XStyle head = base;
        head.fill = XColor {217, 217, 217};
        head.font.italic = true;
        head.alignment.rotation = 90;
        sheet->setString(4, column, "head " + std::to_string(column));
        ASSERT_TRUE(sheet->setStyle(4, column, head));
    }
    ASSERT_TRUE(sheet->merge(1, 2, 1, 7));
    sheet->setString(1, 2, "Boss");
    ASSERT_TRUE(sheet->setStyle(1, 2, 1, 7, base));
    for (uint32_t row = 5; row < 25; ++row) {
        XStyle name = base;
        name.alignment.horizontal = XHorizontal::LEFT;
        name.fill = XColor {static_cast<uint8_t>(row * 10), 128, 64};
        name.font.bold = true;
        sheet->setString(row, 1, "member " + std::to_string(row));
        ASSERT_TRUE(sheet->setStyle(row, 1, name));
        for (uint32_t column = 2; column < 8; ++column) {
            XStyle value = base;
            value.numberFormat = column % 2 == 0 ? "0.0" : "0.00";
            if ((row + column) % 3 == 0) {
                value.fill = XColor {0, 255, 0};
            }
            // a double line around the block
            if (row == 5) {
                value.border.top = XBorderLine::DOUBLE;
            }
            if (row == 24) {
                value.border.bottom = XBorderLine::DOUBLE;
            }
            if (column == 2) {
                value.border.left = XBorderLine::DOUBLE;
            }
            if (column == 7) {
                value.border.right = XBorderLine::DOUBLE;
            }
            if ((row + column) % 5 != 0) { // some cells of the block stay empty
                sheet->setNumber(row, column, row * 1.25 + column);
            }
            ASSERT_TRUE(sheet->setStyle(row, column, value));
        }
    }

    EXPECT_TRUE(isReadable(tree));
    const std::string styles = stylesOf(tree);
    EXPECT_TRUE(has(styles, "<numFmts count=\"1\">")); // "0.0"; "0.00" is known by its number
    EXPECT_TRUE(has(styles, "<borders count=\"10\">")); // none, thin, and the eight places at the edge of the block
    EXPECT_TRUE(psi::xml::XmlParser::loadFromString(styles).isValid());

    // the same workbook, the same bytes
    EXPECT_TRUE(tree.toString() == tree.toString());
}

TEST(XlsxStyleTests, a_style_is_given_by_the_name_of_a_range_or_of_a_cell)
{
    XStyle boxed;
    boxed.border = XBorder::all(XBorderLine::THIN);

    XSheet byName("s");
    EXPECT_TRUE(byName.setStyle("B2:D3", boxed));
    EXPECT_TRUE(byName.setStyle("$f$5:g$5", boxed));
    EXPECT_TRUE(byName.setStyle("A9", boxed));    // one cell
    EXPECT_TRUE(byName.setStyle("$b$9", boxed));
    EXPECT_TRUE(byName.setStyle("C9:C9", boxed)); // a range of one cell, as with numbers

    XSheet byNumbers("s");
    byNumbers.setStyle(1, 1, 2, 3, boxed);
    byNumbers.setStyle(4, 5, 4, 6, boxed);
    byNumbers.setStyle(8, 0, boxed);
    byNumbers.setStyle(8, 1, boxed);
    byNumbers.setStyle(8, 2, 8, 2, boxed);
    EXPECT_EQ(byName.styledCells().size(), 11u);
    EXPECT_TRUE(byName.styledCells() == byNumbers.styledCells());
    EXPECT_TRUE(*byName.style(2, 3) == boxed);

    // an unchanged style makes the cells of the range plain
    EXPECT_TRUE(byName.setStyle("C2:C3", XStyle {}));
    EXPECT_EQ(byName.styledCells().size(), 9u);
    EXPECT_TRUE(byName.style(1, 2) == nullptr);

    // refused: no name of a cell or of a range, corners the wrong way round, a style that is not accepted
    for (const char *range : {"", ":", "B2:", ":D3", "B:D", "2:3", "B0:D3", "B2:D3:E4", "B2 :D3", "Sheet1!B2", "XFE1", "A1:XFE1", "D3:B2", "B3:D2", "D2:B3"}) {
        EXPECT_FALSE(byName.setStyle(range, boxed)) << range;
    }
    XStyle turned = boxed;
    turned.alignment.rotation = 91;
    EXPECT_FALSE(byName.setStyle("B2:D3", turned));
    EXPECT_FALSE(byName.setStyle("B2", turned));
    EXPECT_EQ(byName.styledCells().size(), 9u);
}
