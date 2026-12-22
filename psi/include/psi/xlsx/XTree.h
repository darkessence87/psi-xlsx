#pragma once

#include "XSheet.h"

#include <filesystem>
#include <memory>

namespace psi::xlsx {

class XlsxParser;

/**
 * @brief XTree represents xlsx workbook in memory: its sheets with their cells
 *
 * The formatting a sheet was given (XStyle, the widths of columns, the heights of rows, the
 * frozen rows and columns) is written, but it is not read: a workbook that was read has plain
 * cells. What else a workbook holds (pictures, charts, comments) is not kept.
 */
class XTree final
{
public:
    /**
     * @brief Construct a new XTree object (a workbook without sheets)
     *
     */
    XTree() = default;

    XTree(const XTree &) = delete;
    XTree operator=(const XTree &) = delete;
    XTree(XTree &&) = default;
    XTree &operator=(XTree &&) = default;

    /**
     * @brief Tells whether the workbook was read. A tree given by XlsxParser for data that is no
     * readable workbook is not valid and has no sheets; error() tells why.
     *
     * @return true
     * @return false
     */
    bool isValid() const;

    /**
     * @brief Why the workbook was not read, or why the last addSheet(), renameSheet() or
     * saveToFile() failed
     *
     * @return const std::string&
     */
    const std::string &error() const;

    /**
     * @brief Gives access to the sheets in their order
     *
     * @return const std::vector<std::unique_ptr<XSheet>>&
     */
    const std::vector<std::unique_ptr<XSheet>> &sheets() const;

    /**
     * @brief Get the names of the sheets in their order
     *
     * @return std::vector<std::string>
     */
    std::vector<std::string> getSheetNames() const;

    /**
     * @brief sheet
     *
     * @param name name
     * @return const XSheet* nullptr if there is no such sheet
     */
    const XSheet *sheet(std::string_view name) const;

    /**
     * @brief sheet
     *
     * @param name name
     * @return XSheet* nullptr if there is no such sheet
     */
    XSheet *sheet(std::string_view name);

    /**
     * @brief sheet
     *
     * @param index number of the sheet, from 0
     * @return const XSheet* nullptr if there are fewer sheets
     */
    const XSheet *sheet(size_t index) const;

    /**
     * @brief sheet
     *
     * @param index number of the sheet, from 0
     * @return XSheet* nullptr if there are fewer sheets
     */
    XSheet *sheet(size_t index);

    /**
     * @brief Add a sheet after the others
     *
     * @param name 1 to 31 characters, none of : \ / ? * [ ], no apostrophe at the start or the
     * end, not the name of another sheet (letters A-Z compared without their case)
     * @return XSheet* the new sheet; nullptr if the name is not accepted, see error()
     */
    XSheet *addSheet(std::string_view name);

    /**
     * @brief Give a sheet another name. Formulas that name the sheet ("Old!A1") are not changed.
     *
     * @param name the name it has
     * @param newName the rules of addSheet(); the name the sheet has, in any case of letters,
     * is accepted
     * @return false there is no such sheet or the name is not accepted, see error(); the sheet
     * keeps its name
     */
    bool renameSheet(std::string_view name, std::string_view newName);

    /**
     * @brief Give a sheet another name
     *
     * @param index number of the sheet, from 0
     * @param newName see renameSheet()
     * @return false there are fewer sheets or the name is not accepted, see error()
     */
    bool renameSheet(size_t index, std::string_view newName);

    /**
     * @brief removeSheet
     *
     * @param name name
     * @return true
     * @return false there is no such sheet
     */
    bool removeSheet(std::string_view name);

    /**
     * @brief Represents as xlsx file
     *
     * @param level compression: 0 none, 1 fastest, 9 smallest
     * @return std::string bytes of the file; empty if the workbook has no sheets (a workbook
     * needs one)
     */
    std::string toString(int level = 6) const;

    /**
     * @brief saveToFile
     *
     * @param fName fName
     * @param level see toString()
     * @return true
     * @return false the workbook has no sheets or the file cannot be written; see error()
     */
    bool saveToFile(const std::string &fName, int level = 6);

    /**
     * @brief saveToFile
     *
     * @param fName fName
     * @param level see toString()
     * @return true
     * @return false
     */
    bool saveToFile(const std::wstring &fName, int level = 6);

private:
    bool saveToPath(const std::filesystem::path &path, int level);
    /// Whether a sheet may have this name; @p renamed is the sheet that gets it, if it is there
    /// already. Sets m_error if not.
    bool acceptsName(std::string_view name, const XSheet *renamed);

private:
    std::vector<std::unique_ptr<XSheet>> m_sheets;
    std::string m_error;
    bool m_valid = true;

    friend class XlsxParser;
};

} // namespace psi::xlsx
