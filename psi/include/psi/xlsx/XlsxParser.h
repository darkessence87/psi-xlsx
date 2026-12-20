#pragma once

#include "XTree.h"

namespace psi::xlsx {

/**
 * @brief XlsxParser reads xlsx workbooks (Office Open XML, the format of Excel since 2007).
 *
 * The data is not trusted: whatever the bytes are, a call returns a tree. When the data is no
 * readable workbook, the tree is not valid (XTree::isValid()) and XTree::error() tells why.
 *
 * Read: the sheets in their order with their names; of every cell the value (number, text,
 * boolean, date, error) and the formula; merged cells. A cell is a date when its number format
 * is a date format. Formulas shared by several cells are given to each of them, with the cell
 * names moved the way the program that saved the workbook would move them.
 * Not read: formatting, column widths, pictures, charts, comments, defined names.
 * Refused: files that are no zip archive or lack the parts of a workbook, encrypted workbooks,
 * the old binary format (.xls).
 */
class XlsxParser
{
public:
    /**
     * @brief loadFromFile
     *
     * @param fName fName
     * @return XTree
     */
    static XTree loadFromFile(const std::string &fName);

    /**
     * @brief loadFromFile
     *
     * @param fName fName
     * @return XTree
     */
    static XTree loadFromFile(const std::wstring &fName);

    /**
     * @brief loadFromString
     *
     * @param str bytes of the file
     * @return XTree
     */
    static XTree loadFromString(const std::string &str);

private:
    static XTree loadFromPath(const auto &path);
    static XTree failed(std::string text);
};

} // namespace psi::xlsx
