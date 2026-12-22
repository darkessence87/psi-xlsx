# Description

Reads and writes Excel workbooks (`.xlsx`): sheets, cells with their values and formulas, merged cells. Writes how the cells look: fills, fonts, borders, alignment, number formats, column widths, row heights, frozen rows and columns. Built on [psi-zip](https://github.com/darkessence87/psi-zip) and [psi-xml](https://github.com/darkessence87/psi-xml). No third-party code.

- [*XlsxParser*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XlsxParser.h) — Entry point. Reads a workbook from a file or from bytes into an `XTree`. The bytes are not trusted: whatever they are, the call returns; for what is not a workbook the tree is not valid and tells why (`the part xl/worksheets/sheet1.xml has a cell outside a sheet: XFE1`).
- [*XTree*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XTree.h) — Owns the workbook: its sheets in order. `sheets`, `getSheetNames`, `sheet`, `addSheet`, `renameSheet`, `removeSheet`, a `toString()` serialiser that gives the bytes of the file and `saveToFile()`.
- [*XSheet*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XSheet.h) — A sheet: the cells that hold something, by row and column counted from 0 or by name (`"B7"`). Read: `cells`, `rowCount`, `columnCount`, `at`, `isEmpty`, `getString`, `getNumber`, `getBool`, `getFormula`, `merges`. Change: `set`, `setString`, `setNumber`, `setBool`, `setDate`, `setFormula`, `remove`, `clear`, `merge` (by four numbers or by the name of a range, `"B2:G2"`). `toRef` / `fromRef` convert between a place and a name. Formatting: `setStyle` (a cell or a rectangle, by numbers or by name: `"B2"`, `"B2:G2"`), `setFill`, `setFont`, `setBorder`, `setAlignment`, `setNumberFormat`, `removeStyle`, `style`, `styles`, `styledCells`; `setColumnWidth`, `columnWidth`, `columnWidths`; `setRowHeight`, `rowHeight`, `rowHeights`; `freeze`, `frozen`.
- [*XCell*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XTypes.h) — What a cell holds: a value and a formula (without the leading `=`; empty if there is none).
- [*XValue*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XTypes.h) — `std::variant<XNull, XNumber, XString, bool, XDate, XError>`.
- [*XNumber*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XTypes.h) — `double`, as in Excel.
- [*XString*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XTypes.h) — `std::string`, UTF-8.
- [*XDate*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XTypes.h) — A date, a time or both, kept as Excel keeps it: the number of days since the end of 1899. `fromParts`, `parts` and `toString` (`2024-01-28T12:07:30`) convert it.
- [*XError*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XTypes.h) — The error a cell shows: `#DIV/0!`, `#N/A` ...
- [*XStyle*](https://github.com/darkessence87/psi-xlsx/blob/master/psi/include/psi/xlsx/XTypes.h) — How a cell looks: `fill` (`XColor`, red, green and blue), `font` (`XFont`: name, size, bold, italic), `border` (`XBorder`: for each of the four sides `XBorderLine` `NONE`, `THIN` or `DOUBLE`), `alignment` (`XAlignment`: `XHorizontal` `GENERAL`, `LEFT`, `CENTER`, `RIGHT`; `XVertical` `BOTTOM`, `CENTER`, `TOP`; rotation of the text 0 to 90 degrees; wrap) and `numberFormat` (the text of a format as in Excel: `0.0`, `0.00`).

# What is supported

| | |
|---|---|
| Read | the sheets with their names and order; numbers, texts (shared, inline, with formatting inside: the text alone is taken), booleans, errors, dates; formulas with the value calculated last; a formula written once for a range is given to every cell of it, moved to the place of the cell; merged cells |
| Not kept | formatting is written but not read: the fills, fonts, borders, alignment, number formats, column widths, row heights and frozen rows and columns of a workbook that is read are dropped, its cells are plain. Hyperlinks, comments, pictures, charts, chart sheets, defined names, filters, validation are neither read nor written. A workbook that is read and written again holds the same values and formulas and has lost the rest |
| Refused with a reason in `XTree::error()` | what is not a zip archive or has no workbook in it; a part that is not xml; a cell outside a sheet or with a value that cannot be read; encrypted workbooks and the old binary format `.xls` |
| Written | a workbook Excel, LibreOffice, Google Sheets and other programs open; dates are shown as dates, a date with a time as both, a number below 1 as a time; equal texts are stored once. Formatting: for a cell a fill of one colour, a font (name, size, bold, italic), a border with its own line at each side (none, thin, double), alignment (horizontal, vertical, text turned by 0 to 90 degrees, wrap) and a number format given as text; for a sheet the widths of columns, the heights of rows and frozen rows and columns. Equal fonts, fills, borders, number formats and their combinations are stored once for the whole workbook |

Things to know:
- A number is a date only by the format of its cell. Reading tells them apart by the format (built-in or the workbook's own): `45319` with a date format is `XDate`, without one it is `XNumber`.
- Formulas are not calculated. A formula that was read keeps the value its program calculated last; a formula that is set keeps the value the cell had (give one with `setNumber` and others before `setFormula` if a reader without a calculation must see it). A workbook with formulas is written with the request to calculate it when opened.
- A workbook that counts its days from 1904 is read with the dates converted; written workbooks count from 1900.
- A sheet has at most 1 048 576 rows and 16 384 columns; its name has 1 to 31 characters, none of `: \ / ? * [ ]`, and no two names differ by the case of letters alone. `addSheet`, `renameSheet` and the setters refuse what is outside of that.
- A sheet is renamed by its workbook, `XTree::renameSheet` (by the name it has or by its number), not by `XSheet`: only the workbook knows the names of the other sheets, and a name must differ from them. The rules are those of `addSheet`; the name the sheet has is accepted in any case of letters (`Total` to `TOTAL`). A refused name leaves the sheet as it was and its reason in `XTree::error()`. Formulas that name the sheet (`Old!A1`) are not rewritten: after a rename they point to a sheet that is not there, change them yourself.
- A range is the names of two corners with a colon between them, each as `fromRef` and `freeze` take the name of a cell: `B2:G2`, `b2:g2`, `$B$2:$G$2`. `merge` refuses a range without a colon, with a corner that is no cell of a sheet, of one cell, or with its corners the wrong way round (the first corner is the upper left one). `setStyle` takes a range by the same rules and the name of one cell as well.
- What a file cannot hold is replaced when writing: a number that is not finite by the error `#NUM!`, bytes that are not UTF-8 by U+FFFD.
- Formatting is kept by the sheet beside the cells, not in `XCell`: `XCell::operator==` compares the value and the formula alone, two cells that differ only in how they look are equal. A style needs no value: an empty cell with a style (the border of every cell of a merged area) is written, and it is no cell in `cells()`, `rowCount()` or `isEmpty()`. `set` with `XNull` and `remove` empty a cell and leave its style; `removeStyle` does the opposite; `clear` takes everything.
- `setStyle` replaces the style of a cell; `setFill`, `setFont`, `setBorder`, `setAlignment` and `setNumberFormat` change one part and keep the rest.
- A cell with a date and a style without a number format is still shown as a date; a number format in the style comes first.
- A column width is in characters of the font of the workbook (up to 255), a row height in points (up to 409); 0 gives the size back to the program that shows the sheet.
- `freeze` takes the first cell that scrolls: `"B6"` keeps five rows and one column in view, `"A6"` rows alone, `"B1"` columns alone, `"A1"` nothing.
- A workbook without formatting is written as the same bytes as before formatting was added.
- The same workbook always gives the same bytes.
- The whole workbook is held in memory, the cells in a `std::map` ordered by row and column.

Checked against openpyxl in both directions: the workbooks written by each are read by the other as the same cells, and the formatting written here is read by it as it was set.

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

// how it looks
XStyle head;
head.fill = XColor {217, 217, 217};
head.font.bold = true;
head.border = XBorder::all(XBorderLine::THIN);
head.alignment.horizontal = XHorizontal::CENTER;
sheet->setStyle(0, 0, 0, 1, head);       // A1:B1
sheet->setNumberFormat(1, 1, "0.00");    // 4.50
sheet->setBorder(3, 1, XBorder {XBorderLine::NONE, XBorderLine::NONE, XBorderLine::DOUBLE, XBorderLine::NONE});
sheet->setColumnWidth(0, 14);
sheet->setRowHeight(0, 24);
sheet->freeze("A2");                     // the first row stays in view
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
