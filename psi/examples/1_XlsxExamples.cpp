#include "psi/xlsx/XlsxParser.h"

#include <iostream>

using namespace psi::xlsx;

// Without arguments: builds a workbook with formatting, saves it as example.xlsx and reads it back
// (the values come back; formatting is written but not read).
// With the name of an xlsx file: prints what its sheets hold.
int main(int argc, char *argv[])
{
    std::string name = "example.xlsx";
    if (argc > 1) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage"
        name = argv[1];
#pragma clang diagnostic pop
    } else {
        XTree tree;
        XSheet *sheet = tree.addSheet("Sheet1");
        sheet->setString(0, 0, "Item");
        sheet->setString(0, 1, "Price");
        sheet->setString(0, 2, "Bought");
        sheet->setString(1, 0, "Tea");
        sheet->setNumber(1, 1, 4.5);
        sheet->setDate(1, 2, XDate::fromParts(2024, 1, 28));
        sheet->setString(2, 0, "Coffee");
        sheet->setNumber(2, 1, 7.25);
        sheet->setDate(2, 2, XDate::fromParts(2024, 2, 3, 9, 30));
        sheet->setString(3, 0, "Total");
        sheet->setFormula(3, 1, "SUM(B2:B3)");

        // how it looks: a grey bold head that stays in view, prices with two decimals,
        // a line around every cell and a double line under the last item
        XStyle head;
        head.fill = XColor {217, 217, 217};
        head.font.bold = true;
        head.border = XBorder::all(XBorderLine::THIN);
        head.alignment.horizontal = XHorizontal::CENTER;
        head.alignment.vertical = XVertical::CENTER;
        sheet->setStyle("A1:C1", head); // or by numbers: setStyle(0, 0, 0, 2, head)
        sheet->setRowHeight(0, 24);
        sheet->freeze("A2");
        sheet->setColumnWidth(0, 14);
        sheet->setColumnWidth(2, 18);

        XStyle boxed;
        boxed.border = XBorder::all(XBorderLine::THIN);
        sheet->setStyle(1, 0, 3, 2, boxed); // the cell C4 has no value and gets its border too
        for (uint32_t column = 0; column < 3; ++column) {
            XBorder border = XBorder::all(XBorderLine::THIN);
            border.bottom = XBorderLine::DOUBLE;
            sheet->setBorder(2, column, border);
        }
        for (uint32_t row = 1; row < 4; ++row) {
            sheet->setNumberFormat(row, 1, "0.00"); // the border of the cell stays
        }
        sheet->setFont(3, 0, XFont {"", 0, false, true});

        // a head turned on its side over a narrow column, the text wrapped
        sheet->setString(0, 3, "In stock");
        XStyle turned = head;
        turned.alignment.rotation = 90;
        turned.alignment.wrap = true;
        sheet->setStyle(0, 3, turned);
        sheet->setColumnWidth(3, 4);
        sheet->setRowHeight(0, 48);

        // a note under the table over the width of it, in cells shown as one
        sheet->setString(5, 0, "Prices as of the day they were bought");
        sheet->merge("A6:D6"); // or by numbers: merge(5, 0, 5, 3)

        // the sheet gets its name when it is known; the workbook refuses a name it cannot have
        if (!tree.renameSheet("Sheet1", "Prices")) {
            std::cout << "cannot rename: " << tree.error() << std::endl;
            return 1;
        }
        if (!tree.saveToFile(name)) {
            std::cout << "cannot save: " << tree.error() << std::endl;
            return 1;
        }
    }

    const XTree loaded = XlsxParser::loadFromFile(name);
    if (!loaded.isValid()) {
        std::cout << "cannot read: " << loaded.error() << std::endl;
        return 1;
    }
    for (const auto &sheet : loaded.sheets()) {
        std::cout << "sheet \"" << sheet->name() << "\": " << sheet->rowCount() << " rows, " << sheet->columnCount()
                  << " columns, " << sheet->cells().size() << " cells, " << sheet->merges().size() << " merges" << std::endl;
        size_t shown = 0;
        for (const auto &[place, cell] : sheet->cells()) {
            if (++shown > 12) {
                std::cout << "  ..." << std::endl;
                break;
            }
            std::cout << "  " << XSheet::toRef(place.first, place.second) << " = " << sheet->getString(place.first, place.second);
            if (!cell.formula.empty()) {
                std::cout << "   (=" << cell.formula << ")";
            }
            std::cout << std::endl;
        }
    }
    return 0;
}
