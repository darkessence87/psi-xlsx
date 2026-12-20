#include "psi/xlsx/XlsxParser.h"

#include <iostream>

using namespace psi::xlsx;

// Without arguments: builds a workbook, saves it as example.xlsx and reads it back.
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
        XSheet *sheet = tree.addSheet("Prices");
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
