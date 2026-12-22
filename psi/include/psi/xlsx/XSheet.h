#pragma once

#include "XTypes.h"

#include <map>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace psi::xlsx {

class XTree;

/**
 * @brief XSheet represents one sheet of a workbook in memory: its cells and how they look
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
    /// The cells that have a style, each with the number of its style in styles().
    using StyleMap = std::map<Place, size_t>;
    /// A size by the number of a row or a column.
    using SizeMap = std::map<uint32_t, double>;

    /// A column is at most this many characters wide, a row this many points high.
    static constexpr double MAX_COLUMN_WIDTH = 255;
    static constexpr double MAX_ROW_HEIGHT = 409;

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
     * @brief name. A sheet is renamed by its workbook, which knows the names of the others:
     * XTree::renameSheet().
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
     * @brief Empty a cell. Its style stays: see removeStyle().
     *
     * @return false it held nothing
     */
    bool remove(uint32_t row, uint32_t column);

    /**
     * @brief Empty all cells and remove the merges, the styles, the widths of the columns, the
     * heights of the rows and the freeze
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

    /**
     * @brief Show the cells of a rectangle as one cell
     *
     * @param range the names of two corners with a colon between them, each as fromRef() takes
     * it: "B2:G2", "b2:g2", "$B$2:$G$2"
     * @return false there is no colon, a corner is no name of a cell, or the rectangle is one
     * cell or has its corners the wrong way round
     */
    bool merge(std::string_view range);

    /**
     * @brief Gives access to the different styles the cells of the sheet were given. A style that
     * no cell has any more stays in the list.
     *
     * @return const std::vector<XStyle>&
     */
    const std::vector<XStyle> &styles() const;

    /**
     * @brief Gives access to the cells that have a style, row by row
     *
     * @return const StyleMap&
     */
    const StyleMap &styledCells() const;

    /**
     * @brief The style of a cell
     *
     * @return const XStyle* nullptr for a plain cell
     */
    const XStyle *style(uint32_t row, uint32_t column) const;

    /**
     * @brief Give a cell a style in place of the one it has. The cell needs no value: an empty
     * cell shows its fill and its border. An unchanged XStyle makes the cell plain.
     *
     * @return false the place is outside a sheet, or the style has a rotation above 90 or a font
     * size that is negative, above 409 or no number
     */
    bool setStyle(uint32_t row, uint32_t column, const XStyle &style);

    /**
     * @brief Give every cell of a rectangle a style in place of the one it has
     *
     * @return false the rectangle is outside a sheet or has its corners the wrong way round, or
     * the style is not accepted, see setStyle()
     */
    bool setStyle(uint32_t firstRow, uint32_t firstColumn, uint32_t lastRow, uint32_t lastColumn, const XStyle &style);

    /**
     * @brief Give every cell of a rectangle, or one cell, a style in place of the one it has
     *
     * @param range "B2:G2" as merge() takes it, or the name of one cell: "B2"
     * @return false @p range is neither, the corners are the wrong way round, or the style is
     * not accepted, see setStyle()
     */
    bool setStyle(std::string_view range, const XStyle &style);

    /// @brief Change the fill of a cell; the rest of its style stays. @return false see setStyle()
    bool setFill(uint32_t row, uint32_t column, XColor color);

    /// @brief Change the font of a cell; the rest of its style stays. @return false see setStyle()
    bool setFont(uint32_t row, uint32_t column, const XFont &font);

    /// @brief Change the border of a cell; the rest of its style stays. @return false see setStyle()
    bool setBorder(uint32_t row, uint32_t column, const XBorder &border);

    /// @brief Change the alignment of a cell; the rest of its style stays. @return false see setStyle()
    bool setAlignment(uint32_t row, uint32_t column, const XAlignment &alignment);

    /// @brief Change the number format of a cell ("0.0"); the rest of its style stays.
    /// @return false see setStyle()
    bool setNumberFormat(uint32_t row, uint32_t column, std::string_view format);

    /**
     * @brief Make a cell plain; its value stays
     *
     * @return false it had no style
     */
    bool removeStyle(uint32_t row, uint32_t column);

    /**
     * @brief Gives access to the widths of the columns that were given one
     *
     * @return const SizeMap&
     */
    const SizeMap &columnWidths() const;

    /**
     * @brief The width of a column
     *
     * @return double 0 if the column has the width of the program that shows the sheet
     */
    double columnWidth(uint32_t column) const;

    /**
     * @brief Give a column a width
     *
     * @param width in characters of the font of the workbook, up to 255; 0 takes the width away
     * @return false the column is outside a sheet or the width is negative, above 255 or no number
     */
    bool setColumnWidth(uint32_t column, double width);

    /**
     * @brief Gives access to the heights of the rows that were given one
     *
     * @return const SizeMap&
     */
    const SizeMap &rowHeights() const;

    /**
     * @brief The height of a row
     *
     * @return double 0 if the row is as high as its content needs
     */
    double rowHeight(uint32_t row) const;

    /**
     * @brief Give a row a height
     *
     * @param height in points, up to 409; 0 takes the height away
     * @return false the row is outside a sheet or the height is negative, above 409 or no number
     */
    bool setRowHeight(uint32_t row, double height);

    /**
     * @brief The first cell that moves when the sheet is scrolled: the rows above it and the
     * columns to the left of it stay in view
     *
     * @return Place {0, 0} if nothing is frozen
     */
    Place frozen() const;

    /**
     * @brief Keep the rows above a cell and the columns to the left of it in view
     *
     * @param row the first row that scrolls, from 0: 5 keeps five rows; 0 keeps none
     * @param column the first column that scrolls, from 0
     * @return false the place is outside a sheet
     */
    bool freeze(uint32_t row, uint32_t column);

    /**
     * @brief Keep the rows above a cell and the columns to the left of it in view
     *
     * @param ref the first cell that scrolls: "B6" keeps five rows and one column, "A6" rows
     * alone, "B1" columns alone, "A1" nothing
     * @return false @p ref is no name of a cell
     */
    bool freeze(std::string_view ref);

private:
    XCell *cellFor(uint32_t row, uint32_t column);
    /// The style of a cell to change: a copy of the one it has, or a plain one.
    XStyle styleFor(uint32_t row, uint32_t column) const;

private:
    std::string m_name;
    DataType m_cells;
    std::vector<Merge> m_merges;
    std::vector<XStyle> m_styles;
    /// The number of a style in m_styles by its key.
    std::unordered_map<std::string, size_t> m_styleNumbers;
    StyleMap m_styledCells;
    SizeMap m_columnWidths;
    SizeMap m_rowHeights;
    Place m_frozen {0, 0};

    friend class XTree; // renames the sheet
};

} // namespace psi::xlsx
