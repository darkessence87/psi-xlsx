# Description

Reads and writes Excel workbooks (`.xlsx`): sheets, cells with their values and formulas, merged cells. Built on [psi-zip](https://github.com/darkessence87/psi-zip) and [psi-xml](https://github.com/darkessence87/psi-xml). No third-party code.

- [*XlsxParser*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XlsxParser.h) — Entry point. Reads a workbook from a file or from bytes into an `XTree`. The bytes are not trusted: whatever they are, the call returns; for what is not a workbook the tree is not valid and tells why (`the part xl/worksheets/sheet1.xml has a cell outside a sheet: XFE1`).
- [*XTree*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XTree.h) — Owns the workbook: its sheets in order. `sheets`, `getSheetNames`, `sheet`, `addSheet`, `removeSheet`, a `toString()` serialiser that gives the bytes of the file and `saveToFile()`.
- [*XSheet*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XSheet.h) — A sheet: the cells that hold something, by row and column counted from 0 or by name (`"B7"`). Read: `cells`, `rowCount`, `columnCount`, `at`, `isEmpty`, `getString`, `getNumber`, `getBool`, `getFormula`, `merges`. Change: `set`, `setString`, `setNumber`, `setBool`, `setDate`, `setFormula`, `remove`, `clear`, `merge`. `toRef` / `fromRef` convert between a place and a name.
- [*XCell*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XTypes.h) — What a cell holds: a value and a formula (without the leading `=`; empty if there is none).
- [*XValue*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XTypes.h) — `std::variant<XNull, XNumber, XString, bool, XDate, XError>`.
- [*XNumber*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XTypes.h) — `double`, as in Excel.
- [*XString*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XTypes.h) — `std::string`, UTF-8.
- [*XDate*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XTypes.h) — A date, a time or both, kept as Excel keeps it: the number of days since the end of 1899. `fromParts`, `parts` and `toString` (`2024-01-28T12:07:30`) convert it.
- [*XError*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XTypes.h) — The error a cell shows: `#DIV/0!`, `#N/A` ...

# What is supported

| | |
|---|---|
| Read | the sheets with their names and order; numbers, texts (shared, inline, with formatting inside: the text alone is taken), booleans, errors, dates; formulas with the value calculated last; a formula written once for a range is given to every cell of it, moved to the place of the cell; merged cells |
| Not kept | fonts, colours, borders, number formats, column widths, hyperlinks, comments, pictures, charts, chart sheets, defined names, filters, validation: a workbook that is read and written again holds the same values and formulas and has lost the rest |
| Refused with a reason in `XTree::error()` | what is not a zip archive or has no workbook in it; a part that is not xml; a cell outside a sheet or with a value that cannot be read; encrypted workbooks and the old binary format `.xls` |
| Written | a workbook Excel, LibreOffice, Google Sheets and other programs open; dates are shown as dates, a date with a time as both, a number below 1 as a time; equal texts are stored once |

Things to know:
- A number is a date only by the format of its cell. Reading tells them apart by the format (built-in or the workbook's own): `45319` with a date format is `XDate`, without one it is `XNumber`.
- Formulas are not calculated. A formula that was read keeps the value its program calculated last; a formula that is set keeps the value the cell had (give one with `setNumber` and others before `setFormula` if a reader without a calculation must see it). A workbook with formulas is written with the request to calculate it when opened.
- A workbook that counts its days from 1904 is read with the dates converted; written workbooks count from 1900.
- A sheet has at most 1 048 576 rows and 16 384 columns; its name has 1 to 31 characters, none of `: \ / ? * [ ]`, and no two names differ by the case of letters alone. `addSheet` and the setters refuse what is outside of that.
- What a file cannot hold is replaced when writing: a number that is not finite by the error `#NUM!`, bytes that are not UTF-8 by U+FFFD.
- The same workbook always gives the same bytes.
- The whole workbook is held in memory, the cells in a `std::map` ordered by row and column.

Checked against openpyxl in both directions: the workbooks written by each are read by the other as the same cells.

# Usage

```cpp
#include "psi/xlsx/XlsxParser.h"

#include <iostream>

using namespace psi::xlsx;

XTree tree;
XSheet *sheet = tree.addSheet("Prices");
sheet->setString(0, 0, "Item");
sheet->setString(0, 1, "Price");
sheet->setString(1, 0, "Tea");
sheet->setNumber(1, 1, 4.5);
sheet->setString(2, 0, "Coffee");
sheet->setNumber(2, 1, 7.25);
sheet->setFormula(3, 1, "SUM(B2:B3)");
sheet->setDate(4, 0, XDate::fromParts(2024, 1, 28));
tree.saveToFile("example.xlsx");

const XTree loaded = XlsxParser::loadFromFile("example.xlsx");
if (!loaded.isValid()) {
    std::cout << loaded.error() << std::endl;
}
for (const auto &loadedSheet : loaded.sheets()) {
    for (const auto &[place, cell] : loadedSheet->cells()) {
        std::cout << loadedSheet->name() << " " << XSheet::toRef(place.first, place.second) << ": "
                  << loadedSheet->getString(place.first, place.second) << std::endl;
    }
}
```

# Usage examples
* [1 Xlsx examples](https://github.com/darkessence87/psi-xlsx/blob/master/psi/examples/1_XlsxExamples.cpp)
