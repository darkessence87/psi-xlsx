#include "psi/xlsx/XTree.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <fstream>
#include <unordered_map>

#include "psi/xml/XmlParser.h"
#include "psi/zip/ZipParser.h"

#include "Internal.h"
#include "StyleTable.h"

#pragma clang diagnostic ignored "-Wunsafe-buffer-usage"

namespace psi::xlsx {

namespace {

constexpr const char *NS_MAIN = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";
constexpr const char *NS_DOC_RELS = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";
constexpr const char *NS_PACKAGE_RELS = "http://schemas.openxmlformats.org/package/2006/relationships";
constexpr const char *NS_CONTENT_TYPES = "http://schemas.openxmlformats.org/package/2006/content-types";
constexpr const char *TYPE_PREFIX = "application/vnd.openxmlformats-officedocument.spreadsheetml.";

constexpr const char *DECLARATION = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";

void appendNumber(std::string &out, size_t value)
{
    char buffer[24];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    out.append(buffer, result.ptr);
}

/// The name of a cell: "A1", "AB12".
void appendRef(std::string &out, uint32_t row, uint32_t column)
{
    char letters[8];
    size_t count = 0;
    for (uint32_t n = column + 1; n > 0; n = (n - 1) / 26) {
        letters[count++] = static_cast<char>('A' + (n - 1) % 26);
    }
    while (count > 0) {
        out.push_back(letters[--count]);
    }
    appendNumber(out, size_t(row) + 1);
}

/// <name>text</name>, or <name/> for no text.
void appendElement(std::string &out, const char *name, std::string_view text)
{
    out.push_back('<');
    out.append(name);
    if (text.empty()) {
        out.append("/>");
        return;
    }
    out.push_back('>');
    detail::appendXml(out, text);
    out.append("</");
    out.append(name);
    out.push_back('>');
}

/// The texts of all sheets, each kept once; a cell holds the number of its text.
class SharedStrings final
{
public:
    size_t add(const std::string &text)
    {
        ++m_uses;
        const auto [itr, added] = m_index.try_emplace(text, m_texts.size());
        if (added) {
            m_texts.push_back(&itr->first);
        }
        return itr->second;
    }

    // The parts with the cells are written as text at once: a tree of them first would take most
    // of the time of writing a workbook.
    std::string toXml() const
    {
        std::string out;
        size_t size = 200;
        for (const std::string *text : m_texts) {
            size += text->size() + 20;
        }
        out.reserve(size);
        out.append(DECLARATION);
        out.append("<sst xmlns=\"").append(NS_MAIN).append("\" count=\"");
        appendNumber(out, m_uses);
        out.append("\" uniqueCount=\"");
        appendNumber(out, m_texts.size());
        if (m_texts.empty()) {
            out.append("\"/>");
            return out;
        }
        out.append("\">");
        for (const std::string *text : m_texts) {
            if (text->empty()) {
                out.append("<si><t/></si>");
                continue;
            }
            // without xml:space a reader may drop the spaces at the ends
            out.append(text->front() <= ' ' || text->back() <= ' ' ? "<si><t xml:space=\"preserve\">" : "<si><t>");
            detail::appendXml(out, detail::escapeText(*text));
            out.append("</t></si>");
        }
        out.append("</sst>");
        return out;
    }

private:
    std::unordered_map<std::string, size_t> m_index;
    std::vector<const std::string *> m_texts;
    size_t m_uses = 0;
};

/// <sheetViews> with the rows above @p frozen and the columns to the left of it kept in view.
void appendFreeze(std::string &out, XSheet::Place frozen)
{
    const bool rows = frozen.first != 0;
    const bool columns = frozen.second != 0;
    const char *active = rows && columns ? "bottomRight" : rows ? "bottomLeft" : "topRight";
    out.append("<sheetViews><sheetView workbookViewId=\"0\"><pane");
    if (columns) {
        out.append(" xSplit=\"");
        appendNumber(out, frozen.second);
        out.push_back('"');
    }
    if (rows) {
        out.append(" ySplit=\"");
        appendNumber(out, frozen.first);
        out.push_back('"');
    }
    out.append(" topLeftCell=\"");
    appendRef(out, frozen.first, frozen.second);
    out.append("\" activePane=\"").append(active).append("\" state=\"frozen\"/>");
    // every pane there is has its own selection
    if (rows && columns) {
        out.append("<selection pane=\"topRight\"/><selection pane=\"bottomLeft\"/>");
    }
    out.append("<selection pane=\"").append(active).append("\"/></sheetView></sheetViews>");
}

/// <cols>: columns next to each other with the same width are written as one range.
void appendColumns(std::string &out, const XSheet::SizeMap &widths)
{
    out.append("<cols>");
    for (auto itr = widths.begin(); itr != widths.end();) {
        const uint32_t first = itr->first;
        uint32_t last = first;
        const std::string width = detail::formatNumber(itr->second);
        for (++itr; itr != widths.end() && itr->first == last + 1 && detail::formatNumber(itr->second) == width; ++itr) {
            last = itr->first;
        }
        out.append("<col min=\"");
        appendNumber(out, size_t(first) + 1);
        out.append("\" max=\"");
        appendNumber(out, size_t(last) + 1);
        out.append("\" width=\"").append(width).append("\" customWidth=\"1\"/>");
    }
    out.append("</cols>");
}

/// @param hasFormulas set if a cell has a formula
std::string sheetXml(const XSheet &sheet, SharedStrings &strings, detail::StyleTable &styles, bool &hasFormulas)
{
    const auto &cells = sheet.cells();
    const auto &styled = sheet.styledCells();
    const auto &heights = sheet.rowHeights();

    std::string out;
    out.reserve(300 + cells.size() * 40 + styled.size() * 24);
    out.append(DECLARATION);
    out.append("<worksheet xmlns=\"").append(NS_MAIN).append("\"><dimension ref=\"A1");
    // the cells in use: those with a value and those with a style
    uint32_t rows = sheet.rowCount();
    uint32_t columns = sheet.columnCount();
    if (!styled.empty()) {
        rows = std::max(rows, styled.rbegin()->first.first + 1);
        for (const auto &[place, number] : styled) {
            columns = std::max(columns, place.second + 1);
        }
    }
    if (rows != 0) {
        out.push_back(':');
        appendRef(out, rows - 1, columns - 1);
    }
    out.append("\"/>");

    if (sheet.frozen() != XSheet::Place {0, 0}) {
        appendFreeze(out, sheet.frozen());
    }
    if (!sheet.columnWidths().empty()) {
        appendColumns(out, sheet.columnWidths());
    }

    // The number of the cell format by the style of the sheet (0: none) and the kind of the
    // value: asked of the table once, not for every cell.
    constexpr size_t UNKNOWN = static_cast<size_t>(-1);
    std::array<size_t, detail::StyleTable::KINDS> unknown;
    unknown.fill(UNKNOWN);
    std::vector<std::array<size_t, detail::StyleTable::KINDS>> formats(sheet.styles().size() + 1, unknown);
    const auto formatOf = [&](const size_t *style, detail::StyleTable::Kind kind) {
        size_t &known = formats[style == nullptr ? 0 : *style + 1][kind];
        if (known == UNKNOWN) {
            known = styles.format(style == nullptr ? nullptr : &sheet.styles()[*style], kind);
        }
        return known;
    };

    const bool hasRows = !cells.empty() || !styled.empty() || !heights.empty();
    out.append(hasRows ? "<sheetData>" : "<sheetData/>");
    auto cellItr = cells.begin();
    auto styleItr = styled.begin();
    auto heightItr = heights.begin();
    while (cellItr != cells.end() || styleItr != styled.end() || heightItr != heights.end()) {
        // the next row that has a cell, a style or a height
        uint32_t rowNumber = XSheet::MAX_ROWS;
        if (cellItr != cells.end()) {
            rowNumber = cellItr->first.first;
        }
        if (styleItr != styled.end()) {
            rowNumber = std::min(rowNumber, styleItr->first.first);
        }
        if (heightItr != heights.end()) {
            rowNumber = std::min(rowNumber, heightItr->first);
        }
        out.append("<row r=\"");
        appendNumber(out, size_t(rowNumber) + 1);
        out.push_back('"');
        if (heightItr != heights.end() && heightItr->first == rowNumber) {
            out.append(" ht=\"").append(detail::formatNumber(heightItr->second)).append("\" customHeight=\"1\"");
            ++heightItr;
        }
        const auto inRow = [rowNumber](const auto &itr, const auto &end) { return itr != end && itr->first.first == rowNumber; };
        if (!inRow(cellItr, cells.end()) && !inRow(styleItr, styled.end())) {
            out.append("/>");
            continue;
        }
        out.push_back('>');

        while (inRow(cellItr, cells.end()) || inRow(styleItr, styled.end())) {
            // the next cell of the row: with a value, with a style, or with both
            const bool hasCell = inRow(cellItr, cells.end()) && (!inRow(styleItr, styled.end()) || !(styleItr->first < cellItr->first));
            const bool hasStyle = inRow(styleItr, styled.end()) && (!hasCell || !(cellItr->first < styleItr->first));
            const XSheet::Place place = hasCell ? cellItr->first : styleItr->first;
            static const XCell NO_CELL;
            const XCell &cell = hasCell ? cellItr->second : NO_CELL;
            const size_t *style = hasStyle ? &styleItr->second : nullptr;
            if (hasCell) {
                ++cellItr;
            }
            if (hasStyle) {
                ++styleItr;
            }

            out.append("<c r=\"");
            appendRef(out, place.first, place.second);
            out.push_back('"');
            if (!cell.formula.empty()) {
                hasFormulas = true;
            }

            // the type or the format of the cell, and its value as it is stored
            const char *type = nullptr;
            auto kind = detail::StyleTable::PLAIN;
            std::string value;
            if (const auto *text = std::get_if<XString>(&cell.value)) {
                if (cell.formula.empty()) {
                    type = "s";
                    appendNumber(value, strings.add(*text));
                } else {
                    type = "str"; // the result of a formula is kept in the cell itself
                    value = detail::escapeText(*text);
                }
            } else if (const auto *number = std::get_if<XNumber>(&cell.value)) {
                if (std::isfinite(*number)) {
                    value = detail::formatNumber(*number);
                } else {
                    type = "e";
                    value = "#NUM!";
                }
            } else if (const auto *flag = std::get_if<bool>(&cell.value)) {
                type = "b";
                value = *flag ? "1" : "0";
            } else if (const auto *date = std::get_if<XDate>(&cell.value)) {
                if (std::isfinite(date->serial)) {
                    const bool whole = !(date->serial < std::floor(date->serial)) && !(date->serial > std::floor(date->serial));
                    kind = date->serial >= 0 && date->serial < 1 ? detail::StyleTable::TIME
                           : whole                               ? detail::StyleTable::DATE
                                                                 : detail::StyleTable::DATE_TIME;
                    value = detail::formatNumber(date->serial);
                } else {
                    type = "e";
                    value = "#NUM!";
                }
            } else if (const auto *error = std::get_if<XError>(&cell.value)) {
                type = "e";
                value = error->code;
            }
            if (const size_t format = formatOf(style, kind); format != 0) {
                out.append(" s=\"");
                appendNumber(out, format);
                out.push_back('"');
            }
            if (type != nullptr) {
                out.append(" t=\"").append(type).push_back('"');
            }

            // the formula before the value
            const bool hasValue = !std::holds_alternative<XNull>(cell.value);
            if (cell.formula.empty() && !hasValue) {
                out.append("/>");
                continue;
            }
            out.push_back('>');
            if (!cell.formula.empty()) {
                appendElement(out, "f", cell.formula);
            }
            if (hasValue) {
                appendElement(out, "v", value);
            }
            out.append("</c>");
        }
        out.append("</row>");
    }
    if (hasRows) {
        out.append("</sheetData>");
    }

    if (!sheet.merges().empty()) {
        out.append("<mergeCells count=\"");
        appendNumber(out, sheet.merges().size());
        out.append("\">");
        for (const auto &merge : sheet.merges()) {
            out.append("<mergeCell ref=\"");
            appendRef(out, merge.firstRow, merge.firstColumn);
            out.push_back(':');
            appendRef(out, merge.lastRow, merge.lastColumn);
            out.append("\"/>");
        }
        out.append("</mergeCells>");
    }
    out.append("</worksheet>");
    return out;
}

void addRelationship(xml::XNode &root, size_t id, const std::string &type, const std::string &target)
{
    xml::XNode &node = root.addChild("Relationship");
    node.setAttribute("Id", "rId" + std::to_string(id));
    node.setAttribute("Type", std::string(NS_DOC_RELS) + "/" + type);
    node.setAttribute("Target", target);
}

void addOverride(xml::XNode &root, const std::string &part, const std::string &type)
{
    xml::XNode &node = root.addChild("Override");
    node.setAttribute("PartName", part);
    node.setAttribute("ContentType", std::string(TYPE_PREFIX) + type + "+xml");
}

/// A-Z compared without their case; other letters as they are.
bool sameName(std::string_view a, std::string_view b) noexcept
{
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        const char x = a[i] >= 'A' && a[i] <= 'Z' ? static_cast<char>(a[i] + 32) : a[i];
        const char y = b[i] >= 'A' && b[i] <= 'Z' ? static_cast<char>(b[i] + 32) : b[i];
        if (x != y) {
            return false;
        }
    }
    return true;
}

} // namespace

bool XTree::isValid() const
{
    return m_valid;
}

const std::string &XTree::error() const
{
    return m_error;
}

const std::vector<std::unique_ptr<XSheet>> &XTree::sheets() const
{
    return m_sheets;
}

std::vector<std::string> XTree::getSheetNames() const
{
    std::vector<std::string> names;
    names.reserve(m_sheets.size());
    for (const auto &sheet : m_sheets) {
        names.push_back(sheet->name());
    }
    return names;
}

const XSheet *XTree::sheet(std::string_view name) const
{
    for (const auto &sheet : m_sheets) {
        if (sheet->name() == name) {
            return sheet.get();
        }
    }
    return nullptr;
}

XSheet *XTree::sheet(std::string_view name)
{
    return const_cast<XSheet *>(static_cast<const XTree *>(this)->sheet(name));
}

const XSheet *XTree::sheet(size_t index) const
{
    return index < m_sheets.size() ? m_sheets[index].get() : nullptr;
}

XSheet *XTree::sheet(size_t index)
{
    return index < m_sheets.size() ? m_sheets[index].get() : nullptr;
}

bool XTree::acceptsName(std::string_view name, const XSheet *renamed)
{
    const size_t length = detail::utf16Length(name);
    if (length == 0 || length > 31) {
        m_error = "the name of a sheet has 1 to 31 characters";
        return false;
    }
    if (name.find_first_of(":\\/?*[]") != std::string_view::npos || name.front() == '\'' || name.back() == '\'') {
        m_error = "the name of a sheet may not have : \\ / ? * [ ] in it or an apostrophe at its start or end";
        return false;
    }
    for (const auto &sheet : m_sheets) {
        if (sheet.get() != renamed && sameName(sheet->name(), name)) {
            m_error = "there is a sheet with this name already";
            return false;
        }
    }
    return true;
}

XSheet *XTree::addSheet(std::string_view name)
{
    if (!acceptsName(name, nullptr)) {
        return nullptr;
    }
    m_sheets.push_back(std::make_unique<XSheet>(std::string(name)));
    return m_sheets.back().get();
}

bool XTree::renameSheet(std::string_view name, std::string_view newName)
{
    XSheet *renamed = sheet(name);
    if (renamed == nullptr) {
        m_error = "there is no such sheet";
        return false;
    }
    if (!acceptsName(newName, renamed)) {
        return false;
    }
    // newName may be a part of the name it replaces
    renamed->m_name = std::string(newName);
    return true;
}

bool XTree::renameSheet(size_t index, std::string_view newName)
{
    if (index >= m_sheets.size()) {
        m_error = "there is no such sheet";
        return false;
    }
    if (!acceptsName(newName, m_sheets[index].get())) {
        return false;
    }
    m_sheets[index]->m_name = std::string(newName);
    return true;
}

bool XTree::removeSheet(std::string_view name)
{
    for (auto itr = m_sheets.begin(); itr != m_sheets.end(); ++itr) {
        if ((*itr)->name() == name) {
            m_sheets.erase(itr);
            return true;
        }
    }
    return false;
}

std::string XTree::toString(int level) const
{
    if (m_sheets.empty()) {
        return {};
    }

    // the sheets first: they tell which texts and which cell formats the workbook has
    SharedStrings strings;
    detail::StyleTable styles;
    std::vector<std::string> sheetTexts;
    bool hasFormulas = false;
    bool hasViews = false;
    for (const auto &sheet : m_sheets) {
        sheetTexts.push_back(sheetXml(*sheet, strings, styles, hasFormulas));
        hasViews = hasViews || sheet->frozen() != XSheet::Place {0, 0};
    }

    xml::XTree types("Types");
    types.root()->setAttribute("xmlns", NS_CONTENT_TYPES);
    xml::XNode &rels = types.root()->addChild("Default");
    rels.setAttribute("Extension", "rels");
    rels.setAttribute("ContentType", "application/vnd.openxmlformats-package.relationships+xml");
    xml::XNode &plain = types.root()->addChild("Default");
    plain.setAttribute("Extension", "xml");
    plain.setAttribute("ContentType", "application/xml");
    addOverride(*types.root(), "/xl/workbook.xml", "sheet.main");

    xml::XTree package("Relationships");
    package.root()->setAttribute("xmlns", NS_PACKAGE_RELS);
    addRelationship(*package.root(), 1, "officeDocument", "xl/workbook.xml");

    xml::XTree workbook("workbook");
    workbook.root()->setAttribute("xmlns", NS_MAIN);
    workbook.root()->setAttribute("xmlns:r", NS_DOC_RELS);
    if (hasViews) {
        // the view of a sheet (its frozen rows and columns) belongs to a view of the workbook
        workbook.root()->addChild("bookViews").addChild("workbookView");
    }
    xml::XNode &sheets = workbook.root()->addChild("sheets");

    xml::XTree parts("Relationships");
    parts.root()->setAttribute("xmlns", NS_PACKAGE_RELS);

    for (size_t i = 0; i < m_sheets.size(); ++i) {
        const std::string number = std::to_string(i + 1);
        xml::XNode &sheet = sheets.addChild("sheet");
        sheet.setAttribute("name", detail::escapeText(m_sheets[i]->name()));
        sheet.setAttribute("sheetId", number);
        sheet.setAttribute("r:id", "rId" + number);
        addRelationship(*parts.root(), i + 1, "worksheet", "worksheets/sheet" + number + ".xml");
        addOverride(*types.root(), "/xl/worksheets/sheet" + number + ".xml", "worksheet");
    }
    addRelationship(*parts.root(), m_sheets.size() + 1, "styles", "styles.xml");
    addRelationship(*parts.root(), m_sheets.size() + 2, "sharedStrings", "sharedStrings.xml");
    addOverride(*types.root(), "/xl/styles.xml", "styles");
    addOverride(*types.root(), "/xl/sharedStrings.xml", "sharedStrings");
    if (hasFormulas) {
        // the results are not known here: the program that opens the workbook calculates them
        workbook.root()->addChild("calcPr").setAttribute("fullCalcOnLoad", "1");
    }

    zip::ZTree archive;
    archive.add("[Content_Types].xml", types.toString());
    archive.add("_rels/.rels", package.toString());
    archive.add("xl/workbook.xml", workbook.toString());
    archive.add("xl/_rels/workbook.xml.rels", parts.toString());
    for (size_t i = 0; i < sheetTexts.size(); ++i) {
        archive.add("xl/worksheets/sheet" + std::to_string(i + 1) + ".xml", sheetTexts[i]);
    }
    archive.add("xl/styles.xml", styles.toXml());
    archive.add("xl/sharedStrings.xml", strings.toXml());
    return archive.toString(level);
}

bool XTree::saveToFile(const std::string &fName, int level)
{
    return saveToPath(std::filesystem::path(fName), level);
}

bool XTree::saveToFile(const std::wstring &fName, int level)
{
    return saveToPath(std::filesystem::path(fName), level);
}

bool XTree::saveToPath(const std::filesystem::path &path, int level)
{
    if (m_sheets.empty()) {
        m_error = "a workbook needs a sheet";
        return false;
    }
    const std::string bytes = toString(level);
    if (bytes.empty()) {
        m_error = "the workbook is too large for an xlsx file";
        return false;
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file.is_open()) {
        m_error = "cannot open the file for writing";
        return false;
    }
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    file.close();
    if (file.fail()) {
        m_error = "cannot write the file";
        return false;
    }
    return true;
}

} // namespace psi::xlsx
