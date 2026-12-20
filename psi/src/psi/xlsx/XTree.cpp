#include "psi/xlsx/XTree.h"

#include <cmath>
#include <fstream>
#include <unordered_map>

#include "psi/xml/XmlParser.h"
#include "psi/zip/ZipParser.h"

#include "Internal.h"

namespace psi::xlsx {

namespace {

constexpr const char *NS_MAIN = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";
constexpr const char *NS_DOC_RELS = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";
constexpr const char *NS_PACKAGE_RELS = "http://schemas.openxmlformats.org/package/2006/relationships";
constexpr const char *NS_CONTENT_TYPES = "http://schemas.openxmlformats.org/package/2006/content-types";
constexpr const char *TYPE_PREFIX = "application/vnd.openxmlformats-officedocument.spreadsheetml.";

// The cell formats of styles.xml below, by their number.
constexpr const char *STYLE_DATE = "1";
constexpr const char *STYLE_DATE_TIME = "2";
constexpr const char *STYLE_TIME = "3";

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

    std::string toXml() const
    {
        xml::XTree tree("sst");
        xml::XNode &root = *tree.root();
        root.setAttribute("xmlns", NS_MAIN);
        root.setAttribute("count", std::to_string(m_uses));
        root.setAttribute("uniqueCount", std::to_string(m_texts.size()));
        for (const std::string *text : m_texts) {
            xml::XNode &t = root.addChild("si").addChild("t");
            // without this a reader may drop the spaces at the ends
            if (!text->empty() && (text->front() <= ' ' || text->back() <= ' ')) {
                t.setAttribute("xml:space", "preserve");
            }
            t.setText(detail::escapeText(*text));
        }
        return tree.toString();
    }

private:
    std::unordered_map<std::string, size_t> m_index;
    std::vector<const std::string *> m_texts;
    size_t m_uses = 0;
};

/// @param hasFormulas set if a cell has a formula
std::string sheetXml(const XSheet &sheet, SharedStrings &strings, bool &hasFormulas)
{
    xml::XTree tree("worksheet");
    xml::XNode &root = *tree.root();
    root.setAttribute("xmlns", NS_MAIN);

    const uint32_t rows = sheet.rowCount();
    const uint32_t columns = sheet.columnCount();
    root.addChild("dimension").setAttribute("ref", rows == 0 ? "A1" : "A1:" + XSheet::toRef(rows - 1, columns - 1));

    xml::XNode &data = root.addChild("sheetData");
    xml::XNode *row = nullptr;
    uint32_t rowNumber = 0;
    for (const auto &[place, cell] : sheet.cells()) {
        if (row == nullptr || place.first != rowNumber) {
            rowNumber = place.first;
            row = &data.addChild("row");
            row->setAttribute("r", std::to_string(rowNumber + 1));
        }
        xml::XNode &c = row->addChild("c");
        c.setAttribute("r", XSheet::toRef(place.first, place.second));
        if (!cell.formula.empty()) {
            hasFormulas = true;
        }

        // the attributes first (s, then t), the formula before the value
        std::string value;
        if (const auto *text = std::get_if<XString>(&cell.value)) {
            if (cell.formula.empty()) {
                c.setAttribute("t", "s");
                value = std::to_string(strings.add(*text));
            } else {
                c.setAttribute("t", "str"); // the result of a formula is kept in the cell itself
                value = detail::escapeText(*text);
            }
        } else if (const auto *number = std::get_if<XNumber>(&cell.value)) {
            if (std::isfinite(*number)) {
                value = detail::formatNumber(*number);
            } else {
                c.setAttribute("t", "e");
                value = "#NUM!";
            }
        } else if (const auto *flag = std::get_if<bool>(&cell.value)) {
            c.setAttribute("t", "b");
            value = *flag ? "1" : "0";
        } else if (const auto *date = std::get_if<XDate>(&cell.value)) {
            if (std::isfinite(date->serial)) {
                const bool whole = date->serial == std::floor(date->serial);
                c.setAttribute("s", date->serial >= 0 && date->serial < 1 ? STYLE_TIME : whole ? STYLE_DATE : STYLE_DATE_TIME);
                value = detail::formatNumber(date->serial);
            } else {
                c.setAttribute("t", "e");
                value = "#NUM!";
            }
        } else if (const auto *error = std::get_if<XError>(&cell.value)) {
            c.setAttribute("t", "e");
            value = error->code;
        }
        if (!cell.formula.empty()) {
            c.addChild("f").setText(cell.formula);
        }
        if (!std::holds_alternative<XNull>(cell.value)) {
            c.addChild("v").setText(value);
        }
    }

    if (!sheet.merges().empty()) {
        xml::XNode &merges = root.addChild("mergeCells");
        merges.setAttribute("count", std::to_string(sheet.merges().size()));
        for (const auto &merge : sheet.merges()) {
            merges.addChild("mergeCell")
                .setAttribute("ref", XSheet::toRef(merge.firstRow, merge.firstColumn) + ":"
                                         + XSheet::toRef(merge.lastRow, merge.lastColumn));
        }
    }
    return tree.toString();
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
