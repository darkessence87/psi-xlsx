#pragma once

#include "XTypes.h"

#include <map>
#include <string_view>
#include <utility>
#include <vector>

namespace psi::xlsx {

/**
 * @brief XSheet represents one sheet of a workbook in memory: its cells
 *
 * Rows and columns are counted from 0: the cell "A1" is row 0, column 0; "C2" is row 1,
 * column 2. toRef() and fromRef() convert.
 */
class XSheet final
{
public:
    /// A sheet has no more rows and columns than this.
    static constexpr uint32_t MAX_ROWS = 1048576;
    static constexpr uint32_t MAX_COLUMNS = 16384;

    /// A cell by its place: {row, column}. The cells are kept row by row, in a row left to right.
    using Place = std::pair<uint32_t, uint32_t>;
    using DataType = std::map<Place, XCell>;

    /// Cells that are shown as one: the corners, both included.
    struct Merge {
        uint32_t firstRow = 0;
        uint32_t firstColumn = 0;
        uint32_t lastRow = 0;
        uint32_t lastColumn = 0;

        bool operator==(const Merge &other) const = default;
    };

    /**
     * @brief Construct a new XSheet object
     *
     * @param name name
     */
    explicit XSheet(std::string name);

    XSheet(const XSheet &) = delete;
    XSheet &operator=(const XSheet &) = delete;

    /**
     * @brief The name of a cell
     *
     * @param row row, from 0
     * @param column column, from 0
     * @return std::string "A1" for (0, 0); empty if the place is outside a sheet
     */
    static std::string toRef(uint32_t row, uint32_t column);

    /**
     * @brief The place of a cell by its name
     *
     * @param ref "A1", "c2", "$C$2"
     * @param row receives the row, from 0
     * @param column receives the column, from 0
     * @return true
     * @return false it is no name of a cell of a sheet
     */
    static bool fromRef(std::string_view ref, uint32_t &row, uint32_t &column);

    /**
     * @brief name
     *
     * @return const std::string&
     */
    const std::string &name() const;

    /**
     * @brief Gives access to the cells that hold something, row by row
     *
     * @return const DataType&
     */
    const DataType &cells() const;

    /**
     * @brief The number of rows in use: the last row that holds something, plus 1
     *
     * @return uint32_t 0 for an empty sheet
     */
    uint32_t rowCount() const;

    /**
     * @brief The number of columns in use: the last column that holds something, plus 1
     *
     * @return uint32_t 0 for an empty sheet
     */
    uint32_t columnCount() const;

    /**
     * @brief at
     *
     * @param row row
     * @param column column
     * @return const XCell* the cell, nullptr if it holds nothing
     */
    const XCell *at(uint32_t row, uint32_t column) const;

    /**
     * @brief at
     *
     * @param ref name of the cell, e.g. "B3"
     * @return const XCell* the cell, nullptr if it holds nothing or @p ref is no name of a cell
     */
    const XCell *at(std::string_view ref) const;

    /**
     * @brief Tells whether the cell holds neither a value nor a formula
     */
    bool isEmpty(uint32_t row, uint32_t column) const;

    /**
     * @brief Get the value of a cell as text: a string as it is, a number in its shortest form
     * ("1.5", "100"), a boolean as "TRUE" or "FALSE", a date as XDate::toString(), an error as
     * its code
     *
     * @return std::string empty if the cell holds nothing
     */
    std::string getString(uint32_t row, uint32_t column) const;

    /**
     * @brief Get the value of a cell as a number: a number as it is, a date as its day count,
     * a boolean as 1 or 0, a string if it is the text of a number
     *
     * @return double 0 if the cell holds nothing or something that is no number
     */
    double getNumber(uint32_t row, uint32_t column) const;

    /**
     * @brief Get the value of a cell as a boolean: a boolean as it is, a number other than 0
     * as true
     *
     * @return false if the cell holds nothing or something else
     */
    bool getBool(uint32_t row, uint32_t column) const;

    /**
     * @brief Get the formula of a cell
     *
     * @return std::string without the leading '='; empty if the cell has none
     */
    std::string getFormula(uint32_t row, uint32_t column) const;

    /**
     * @brief Give a cell a value; its formula, if it had one, is removed. XNull empties the cell.
     *
     * @return false the place is outside a sheet
     */
    bool set(uint32_t row, uint32_t column, XValue value);

    /// @brief Give a cell a text. @return false the place is outside a sheet
    bool setString(uint32_t row, uint32_t column, std::string_view value);

    /// @brief Give a cell a number. @return false the place is outside a sheet
    bool setNumber(uint32_t row, uint32_t column, double value);

    /// @brief Give a cell a boolean. @return false the place is outside a sheet
    bool setBool(uint32_t row, uint32_t column, bool value);

    /// @brief Give a cell a date. @return false the place is outside a sheet
    bool setDate(uint32_t row, uint32_t column, XDate value);

    /**
     * @brief Give a cell a formula. The value the cell has stays as the last calculated one;
     * a program that opens the workbook calculates it anew.
     *
     * @param formula without the leading '=', e.g. "SUM(A1:A3)"; empty removes the formula
     * @return false the place is outside a sheet
     */
    bool setFormula(uint32_t row, uint32_t column, std::string_view formula);

    /**
     * @brief Empty a cell
     *
     * @return false it held nothing
     */
    bool remove(uint32_t row, uint32_t column);

    /**
     * @brief Empty all cells and remove the merges
     *
     */
    void clear();

    /**
     * @brief Gives access to the merges
     *
     * @return const std::vector<Merge>&
     */
    const std::vector<Merge> &merges() const;

    /**
     * @brief Show the cells of a rectangle as one cell
     *
     * @return false the rectangle is outside a sheet, is one cell, or has its corners the wrong
     * way round
     */
    bool merge(uint32_t firstRow, uint32_t firstColumn, uint32_t lastRow, uint32_t lastColumn);

private:
    XCell *cellFor(uint32_t row, uint32_t column);

private:
    std::string m_name;
    DataType m_cells;
    std::vector<Merge> m_merges;
};

} // namespace psi::xlsx
