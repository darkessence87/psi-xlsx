#include "psi/xlsx/XlsxParser.h"

#include <filesystem>
#include <fstream>
#include <unordered_map>

#include "psi/xml/XmlParser.h"
#include "psi/zip/ZipParser.h"

#include "Internal.h"

namespace psi::xlsx {

namespace {

using xml::XNode;

/// The name without its namespace prefix: a workbook may be written with or without prefixes.
bool isNamed(const XNode &node, std::string_view local) noexcept
{
    return node.localName() == local;
}

/// The child elements with this name, whatever their prefix.
template <typename F>
void forEachChild(const XNode &node, std::string_view local, F &&function)
{
    for (const auto &value : node.content()) {
        const auto *child = std::get_if<std::unique_ptr<XNode>>(&value);
        if (child != nullptr && isNamed(**child, local)) {
            function(**child);
        }
    }
}

const XNode *childNamed(const XNode &node, std::string_view local) noexcept
{
    for (const auto &value : node.content()) {
        const auto *child = std::get_if<std::unique_ptr<XNode>>(&value);
        if (child != nullptr && isNamed(**child, local)) {
            return child->get();
        }
    }
    return nullptr;
}

/// The attribute with this name and a prefix ("r:id" for "id"), or nullptr.
const std::string *prefixedAttribute(const XNode &node, std::string_view local) noexcept
{
    for (const auto &attribute : node.attributes()) {
        const std::string_view name = attribute.name;
        if (name.size() > local.size() + 1 && name.ends_with(local) && name[name.size() - local.size() - 1] == ':') {
            return &attribute.value;
        }
    }
    return nullptr;
}

bool isTrue(const std::string *value) noexcept
{
    return value != nullptr && (*value == "1" || *value == "true");
}

/// The folder of a part: "xl/" for "xl/workbook.xml", "" for "workbook.xml".
std::string folderOf(const std::string &path)
{
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
}

/// The name in the archive of the part a relationship points to. @p target is relative to
/// @p folder, or starts with '/' and is counted from the root of the archive.
std::string resolve(const std::string &folder, std::string_view target)
{
    std::vector<std::string_view> pieces;
    std::string_view base = folder;
    if (!target.empty() && target.front() == '/') {
        base = {};
        target.remove_prefix(1);
    }
    for (const std::string_view path : {base, target}) {
        size_t at = 0;
        while (at < path.size()) {
            size_t slash = path.find('/', at);
            slash = slash == std::string_view::npos ? path.size() : slash;
            const std::string_view piece = path.substr(at, slash - at);
            if (piece == "..") {
                if (!pieces.empty()) {
                    pieces.pop_back();
                }
            } else if (!piece.empty() && piece != ".") {
                pieces.push_back(piece);
            }
            at = slash + 1;
        }
    }
    std::string result;
    for (const auto piece : pieces) {
        if (!result.empty()) {
            result.push_back('/');
        }
        result.append(piece);
    }
    return result;
}

struct Relationship {
    std::string type;
    std::string part; ///< its name in the archive
};

/// Reads one workbook. Every function that returns bool returns false after fail() was called.
class Reader final
{
public:
    explicit Reader(const zip::ZTree &archive) noexcept
        : m_archive(archive)
    {
    }

    const std::string &error() const noexcept
    {
        return m_error;
    }

    bool read(std::vector<std::unique_ptr<XSheet>> &sheets)
    {
        // the package tells where the workbook is
        std::string workbookPath = "xl/workbook.xml";
        if (m_archive.at("_rels/.rels") != nullptr) {
            std::unordered_map<std::string, Relationship> package;
            if (!readRelationships("_rels/.rels", "", package)) {
                return false;
            }
            for (const auto &[id, relationship] : package) {
                if (relationship.type.ends_with("/officeDocument")) {
                    workbookPath = relationship.part;
                }
            }
        }
        xml::XTree workbook;
        if (!loadPart(workbookPath, workbook)) {
            return false;
        }
        if (!isNamed(*workbook.root(), "workbook")) {
            return fail("the part " + workbookPath + " is not a workbook");
        }
        const XNode *properties = childNamed(*workbook.root(), "workbookPr");
        m_date1904 = properties != nullptr && isTrue(properties->attribute("date1904"));

        const std::string folder = folderOf(workbookPath);
        const std::string name = workbookPath.substr(folder.size());
        std::unordered_map<std::string, Relationship> parts;
        if (!readRelationships(folder + "_rels/" + name + ".rels", folder, parts)) {
            return false;
        }
        for (const auto &[id, relationship] : parts) {
            if (relationship.type.ends_with("/sharedStrings") && !readStrings(relationship.part)) {
                return false;
            }
            if (relationship.type.ends_with("/styles") && !readStyles(relationship.part)) {
                return false;
            }
        }

        const XNode *list = childNamed(*workbook.root(), "sheets");
        if (list == nullptr) {
            return fail("the workbook has no list of sheets");
        }
        bool good = true;
        forEachChild(*list, "sheet", [&](const XNode &entry) {
            if (!good) {
                return;
            }
            const std::string *sheetName = entry.attribute("name");
            const std::string *id = prefixedAttribute(entry, "id");
            const auto part = id == nullptr ? parts.end() : parts.find(*id);
            if (sheetName == nullptr || part == parts.end()) {
                good = fail("the workbook lists a sheet without a name or without its part");
                return;
            }
            if (!part->second.type.ends_with("/worksheet")) {
                return; // a chart sheet, a macro sheet: no cells
            }
            auto sheet = std::make_unique<XSheet>(detail::unescapeText(*sheetName));
            good = readSheet(part->second.part, *sheet);
            sheets.push_back(std::move(sheet));
        });
        if (good && sheets.empty()) {
            return fail("the workbook has no sheets");
        }
        return good;
    }

private:
    bool fail(std::string text)
    {
        m_error = std::move(text);
        return false;
    }

    bool loadPart(const std::string &path, xml::XTree &tree)
    {
        const zip::ZData *data = m_archive.at(path);
        if (data == nullptr) {
            return fail("not a workbook: the part " + path + " is missing");
        }
        tree = xml::XmlParser::loadFromString(std::string_view(reinterpret_cast<const char *>(data->data()), data->size()));
        if (!tree.isValid()) {
            return fail("the part " + path + " is not xml: " + tree.error());
        }
        return true;
    }

    /// @param folder what the targets are relative to
    bool readRelationships(const std::string &path, const std::string &folder, std::unordered_map<std::string, Relationship> &out)
    {
        xml::XTree tree;
        if (!loadPart(path, tree)) {
            return false;
        }
        forEachChild(*tree.root(), "Relationship", [&](const XNode &node) {
            const std::string *id = node.attribute("Id");
            const std::string *type = node.attribute("Type");
            const std::string *target = node.attribute("Target");
            if (id != nullptr && type != nullptr && target != nullptr && node.getAttribute("TargetMode") != "External") {
                out[*id] = {*type, resolve(folder, *target)};
            }
        });
        return true;
    }

    /// The text of <si> or <is>: its <t>, or the <t> of its runs <r>; phonetic hints are left out.
    static std::string textOf(const XNode &item)
    {
        std::string text;
        for (const auto &value : item.content()) {
            const auto *child = std::get_if<std::unique_ptr<XNode>>(&value);
            if (child == nullptr) {
                continue;
            }
            if (isNamed(**child, "t")) {
                text += (*child)->text();
            } else if (isNamed(**child, "r")) {
                forEachChild(**child, "t", [&text](const XNode &t) { text += t.text(); });
            }
        }
        return detail::unescapeText(text);
    }

    bool readStrings(const std::string &path)
    {
        xml::XTree tree;
        if (!loadPart(path, tree)) {
            return false;
        }
        forEachChild(*tree.root(), "si", [this](const XNode &item) { m_strings.push_back(textOf(item)); });
        return true;
    }

    /// Which cell formats show dates.
    bool readStyles(const std::string &path)
    {
        xml::XTree tree;
        if (!loadPart(path, tree)) {
            return false;
        }
        std::unordered_map<unsigned, std::string> codes;
        if (const XNode *formats = childNamed(*tree.root(), "numFmts")) {
            forEachChild(*formats, "numFmt", [&codes](const XNode &format) {
                double id = 0;
                if (detail::parseNumber(format.getAttribute("numFmtId"), id) && id >= 0 && id < 1e9) {
                    codes[static_cast<unsigned>(id)] = format.getAttribute("formatCode");
                }
            });
        }
        if (const XNode *formats = childNamed(*tree.root(), "cellXfs")) {
            forEachChild(*formats, "xf", [&](const XNode &format) {
                double id = 0;
                bool date = false;
                if (detail::parseNumber(format.getAttribute("numFmtId"), id) && id >= 0 && id < 1e9) {
                    const auto code = codes.find(static_cast<unsigned>(id));
                    date = detail::isDateFormat(static_cast<unsigned>(id), code == codes.end() ? std::string_view() : code->second);
                }
                m_dateStyles.push_back(date);
            });
        }
        return true;
    }

    bool readSheet(const std::string &path, XSheet &sheet)
    {
        xml::XTree tree;
        if (!loadPart(path, tree)) {
            return false;
        }
        const XNode *data = childNamed(*tree.root(), "sheetData");
        if (data == nullptr) {
            return fail("the part " + path + " is not a sheet");
        }

        struct Shared {
            uint32_t row = 0;
            uint32_t column = 0;
            std::string formula;
        };
        std::unordered_map<std::string, Shared> shared; // by the number the workbook gives them

        bool good = true;
        uint32_t nextRow = 0;
        forEachChild(*data, "row", [&](const XNode &rowNode) {
            if (!good) {
                return;
            }
            // a row and a cell may leave out their place: then they follow the one before
            uint32_t row = nextRow;
            if (const std::string *r = rowNode.attribute("r")) {
                double number = 0;
                if (!detail::parseNumber(*r, number) || number < 1 || number > XSheet::MAX_ROWS) {
                    good = fail("the part " + path + " has a row outside a sheet: " + *r);
                    return;
                }
                row = static_cast<uint32_t>(number) - 1;
            }
            nextRow = row + 1;

            uint32_t nextColumn = 0;
            forEachChild(rowNode, "c", [&](const XNode &cellNode) {
                if (!good) {
                    return;
                }
                uint32_t cellRow = row;
                uint32_t column = nextColumn;
                if (const std::string *r = cellNode.attribute("r")) {
                    if (!XSheet::fromRef(*r, cellRow, column)) {
                        good = fail("the part " + path + " has a cell outside a sheet: " + *r);
                        return;
                    }
                }
                if (cellRow >= XSheet::MAX_ROWS || column >= XSheet::MAX_COLUMNS) {
                    good = fail("the part " + path + " has a cell outside a sheet");
                    return;
                }
                nextColumn = column + 1;

                XCell cell;
                if (!readValue(cellNode, cell.value)) {
                    good = fail("the part " + path + " has a cell that cannot be read: " + XSheet::toRef(cellRow, column));
                    return;
                }
                if (const XNode *f = childNamed(cellNode, "f")) {
                    cell.formula = f->text();
                    if (f->getAttribute("t") == "shared") {
                        const std::string group = f->getAttribute("si");
                        if (!cell.formula.empty()) {
                            shared[group] = {cellRow, column, cell.formula};
                        } else if (const auto master = shared.find(group); master != shared.end()) {
                            cell.formula = detail::shiftFormula(master->second.formula,
                                                                static_cast<long>(cellRow) - static_cast<long>(master->second.row),
                                                                static_cast<long>(column) - static_cast<long>(master->second.column));
                        }
                    }
                }
                if (std::holds_alternative<XNull>(cell.value) && cell.formula.empty()) {
                    return; // a cell with formatting only
                }
                const std::string formula = std::move(cell.formula);
                sheet.set(cellRow, column, std::move(cell.value));
                if (!formula.empty()) {
                    sheet.setFormula(cellRow, column, formula);
                }
            });
        });
        if (!good) {
            return false;
        }

        if (const XNode *merges = childNamed(*tree.root(), "mergeCells")) {
            forEachChild(*merges, "mergeCell", [&sheet](const XNode &merge) {
                const std::string ref = merge.getAttribute("ref");
                const size_t colon = ref.find(':');
                uint32_t firstRow = 0;
                uint32_t firstColumn = 0;
                uint32_t lastRow = 0;
                uint32_t lastColumn = 0;
                if (colon != std::string::npos && XSheet::fromRef(std::string_view(ref).substr(0, colon), firstRow, firstColumn)
                    && XSheet::fromRef(std::string_view(ref).substr(colon + 1), lastRow, lastColumn)) {
                    sheet.merge(firstRow, firstColumn, lastRow, lastColumn); // a range that makes no sense is left out
                }
            });
        }
        return true;
    }

    /// The value of <c>, by its type t and its format s.
    bool readValue(const XNode &cellNode, XValue &value) const
    {
        const std::string type = cellNode.getAttribute("t");
        if (type == "inlineStr") {
            if (const XNode *is = childNamed(cellNode, "is")) {
                value = textOf(*is);
            }
            return true;
        }
        const XNode *v = childNamed(cellNode, "v");
        if (v == nullptr) {
            return true; // nothing in the cell
        }
        const std::string text = v->text();

        if (type == "s") {
            double index = 0;
            if (!detail::parseNumber(text, index) || index < 0 || index >= static_cast<double>(m_strings.size())) {
                return false;
            }
            value = m_strings[static_cast<size_t>(index)];
        } else if (type == "str") {
            value = detail::unescapeText(text);
        } else if (type == "b") {
            value = text == "1" || text == "true";
        } else if (type == "e") {
            value = XError {text};
        } else if (type == "d") {
            XDate date;
            if (detail::parseIsoDate(text, date)) {
                value = date;
            } else {
                value = text;
            }
        } else if (type.empty() || type == "n") {
            if (text.empty()) {
                return true;
            }
            double number = 0;
            if (!detail::parseNumber(text, number)) {
                return false;
            }
            double style = 0;
            const bool styled = detail::parseNumber(cellNode.getAttribute("s"), style) && style >= 0
                                && style < static_cast<double>(m_dateStyles.size());
            if (styled && m_dateStyles[static_cast<size_t>(style)]) {
                // the workbook may count its days from 1904: 1462 days later than the usual count
                value = XDate {m_date1904 ? number + 1462 : number};
            } else {
                value = number;
            }
        } else {
            return false;
        }
        return true;
    }

    const zip::ZTree &m_archive;
    std::vector<std::string> m_strings;
    std::vector<bool> m_dateStyles; ///< by the number of the cell format
    bool m_date1904 = false;
    std::string m_error;
};

} // namespace

XTree XlsxParser::failed(std::string text)
{
    XTree tree;
    tree.m_valid = false;
    tree.m_error = std::move(text);
    return tree;
}

XTree XlsxParser::loadFromPath(const auto &path)
{
    std::ifstream file(std::filesystem::path(path), std::ios::binary);
    if (!file.is_open()) {
        return failed("cannot open the file");
    }
    file.seekg(0, std::ios::end);
    const auto size = file.tellg();
    if (size < 0) {
        return failed("cannot read the file");
    }
    file.seekg(0, std::ios::beg);
    std::string bytes(static_cast<size_t>(size), '\0');
    file.read(bytes.data(), size);
    if (file.gcount() != size) {
        return failed("cannot read the file");
    }
    return loadFromString(bytes);
}

XTree XlsxParser::loadFromFile(const std::string &fName)
{
    return loadFromPath(fName);
}

XTree XlsxParser::loadFromFile(const std::wstring &fName)
{
    return loadFromPath(fName);
}

XTree XlsxParser::loadFromString(const std::string &str)
{
    // an encrypted workbook and the old .xls are not zip archives but compound files
    if (str.starts_with("\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1")) {
        return failed("not an xlsx file: it is an encrypted workbook or the old binary format (.xls)");
    }
    const zip::ZTree archive = zip::ZipParser::loadFromString(str);
    if (!archive.isValid()) {
        return failed("not an xlsx file: " + archive.error());
    }
    Reader reader(archive);
    std::vector<std::unique_ptr<XSheet>> sheets;
    if (!reader.read(sheets)) {
        return failed(reader.error());
    }
    XTree tree;
    tree.m_sheets = std::move(sheets);
    return tree;
}

} // namespace psi::xlsx
