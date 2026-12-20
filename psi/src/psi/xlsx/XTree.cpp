#include "psi/xlsx/XTree.h"

#include <charconv>
#include <cmath>
#include <fstream>
#include <unordered_map>

#include "psi/xml/XmlParser.h"
#include "psi/zip/ZipParser.h"

#include "Internal.h"

#pragma clang diagnostic ignored "-Wunsafe-buffer-usage"

namespace psi::xlsx {

namespace {

constexpr const char *NS_MAIN = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";
constexpr const char *NS_DOC_RELS = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";
constexpr const char *NS_PACKAGE_RELS = "http://schemas.openxmlformats.org/package/2006/relationships";
constexpr const char *NS_CONTENT_TYPES = "http://schemas.openxmlformats.org/package/2006/content-types";
constexpr const char *TYPE_PREFIX = "application/vnd.openxmlformats-officedocument.spreadsheetml.";

// The cell formats of styles.xml below, by their number.
constexpr char STYLE_DATE = '1';
constexpr char STYLE_DATE_TIME = '2';
constexpr char STYLE_TIME = '3';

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

/// The least a program needs to show the cells: one font, the two fills and the border that must
/// be there, and four cell formats - plain, date (format 14), date with time (22), time (21).
constexpr const char *STYLES =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
    "<fonts count=\"1\"><font><sz val=\"11\"/><name val=\"Calibri\"/></font></fonts>"
    "<fills count=\"2\"><fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill></fills>"
    "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
    "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
    "<cellXfs count=\"4\">"
    "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>"
    "<xf numFmtId=\"14\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/>"
    "<xf numFmtId=\"22\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/>"
    "<xf numFmtId=\"21\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/>"
    "</cellXfs>"
    "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles>"
    "</styleSheet>";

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

/// @param hasFormulas set if a cell has a formula
std::string sheetXml(const XSheet &sheet, SharedStrings &strings, bool &hasFormulas)
{
    std::string out;
    out.reserve(300 + sheet.cells().size() * 40);
    out.append(DECLARATION);
    out.append("<worksheet xmlns=\"").append(NS_MAIN).append("\"><dimension ref=\"A1");
    const uint32_t rows = sheet.rowCount();
    const uint32_t columns = sheet.columnCount();
    if (rows != 0) {
        out.push_back(':');
        appendRef(out, rows - 1, columns - 1);
    }
    out.append("\"/>");

    out.append(sheet.cells().empty() ? "<sheetData/>" : "<sheetData>");
    bool inRow = false;
    uint32_t rowNumber = 0;
    for (const auto &[place, cell] : sheet.cells()) {
        if (!inRow || place.first != rowNumber) {
            if (inRow) {
                out.append("</row>");
            }
            inRow = true;
            rowNumber = place.first;
            out.append("<row r=\"");
            appendNumber(out, size_t(rowNumber) + 1);
            out.append("\">");
        }
        out.append("<c r=\"");
        appendRef(out, place.first, place.second);
        out.push_back('"');
        if (!cell.formula.empty()) {
            hasFormulas = true;
        }

        // the type or the format of the cell, and its value as it is stored
        const char *type = nullptr;
        char style = 0;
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
                style = date->serial >= 0 && date->serial < 1 ? STYLE_TIME : whole ? STYLE_DATE : STYLE_DATE_TIME;
                value = detail::formatNumber(date->serial);
            } else {
                type = "e";
                value = "#NUM!";
            }
        } else if (const auto *error = std::get_if<XError>(&cell.value)) {
            type = "e";
            value = error->code;
        }
        if (style != 0) {
            out.append(" s=\"");
            out.push_back(style);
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
    if (inRow) {
        out.append("</row>");
    }
    if (!sheet.cells().empty()) {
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

XSheet *XTree::addSheet(std::string_view name)
{
    const size_t length = detail::utf16Length(name);
    if (length == 0 || length > 31) {
        m_error = "the name of a sheet has 1 to 31 characters";
        return nullptr;
    }
    if (name.find_first_of(":\\/?*[]") != std::string_view::npos || name.front() == '\'' || name.back() == '\'') {
        m_error = "the name of a sheet may not have : \\ / ? * [ ] in it or an apostrophe at its start or end";
        return nullptr;
    }
    for (const auto &sheet : m_sheets) {
        if (sameName(sheet->name(), name)) {
            m_error = "there is a sheet with this name already";
            return nullptr;
        }
    }
    m_sheets.push_back(std::make_unique<XSheet>(std::string(name)));
    return m_sheets.back().get();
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

    // the sheets first: they tell which texts the workbook has
    SharedStrings strings;
    std::vector<std::string> sheetTexts;
    bool hasFormulas = false;
    for (const auto &sheet : m_sheets) {
        sheetTexts.push_back(sheetXml(*sheet, strings, hasFormulas));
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
    archive.add("xl/styles.xml", STYLES);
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
