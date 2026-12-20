#pragma once

#include "psi/xlsx/XlsxParser.h"
#include "psi/zip/ZipParser.h"

#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>

namespace psi::xlsx::test {

/// The same "random" numbers on every run and every machine.
class Random final
{
public:
    explicit Random(uint64_t seed) noexcept
        : m_state(seed * 2 + 1)
    {
    }

    uint32_t next() noexcept
    {
        m_state = m_state * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<uint32_t>(m_state >> 33);
    }

    size_t below(size_t limit) noexcept
    {
        return next() % limit;
    }

private:
    uint64_t m_state;
};

inline std::string readFile(const std::string &name)
{
    std::ifstream file(name, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

/// Whether two sheets have the same name, cells (values and formulas) and merges.
inline bool same(const XSheet &a, const XSheet &b)
{
    return a.name() == b.name() && a.cells() == b.cells() && a.merges() == b.merges();
}

inline bool same(const XTree &a, const XTree &b)
{
    if (a.sheets().size() != b.sheets().size()) {
        return false;
    }
    for (size_t i = 0; i < a.sheets().size(); ++i) {
        if (!same(*a.sheets()[i], *b.sheets()[i])) {
            return false;
        }
    }
    return true;
}

inline const char *const RELS = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";

/// The parts of a workbook with one sheet "S", written by hand, so that a test can give the
/// reader forms that the writer of this library never produces.
struct Package {
    std::string sheet = "<worksheet><sheetData/></worksheet>";
    std::string strings;    ///< no part if empty
    std::string styles;     ///< no part if empty
    std::string properties; ///< goes into <workbook>, e.g. <workbookPr date1904="1"/>
    bool withSheetPart = true;

    std::string toString() const
    {
        const std::string type = std::string("Type=\"") + RELS + "/";
        zip::ZTree archive;
        archive.add("_rels/.rels", "<Relationships><Relationship Id=\"rId1\" " + type + "officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>");
        archive.add("xl/workbook.xml", std::string("<workbook xmlns:r=\"") + RELS + "\">" + properties
                                           + "<sheets><sheet name=\"S\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>");
        std::string parts = "<Relationships><Relationship Id=\"rId1\" " + type + "worksheet\" Target=\"worksheets/sheet1.xml\"/>";
        if (!strings.empty()) {
            parts += "<Relationship Id=\"rId2\" " + type + "sharedStrings\" Target=\"sharedStrings.xml\"/>";
            archive.add("xl/sharedStrings.xml", strings);
        }
        if (!styles.empty()) {
            parts += "<Relationship Id=\"rId3\" " + type + "styles\" Target=\"styles.xml\"/>";
            archive.add("xl/styles.xml", styles);
        }
        archive.add("xl/_rels/workbook.xml.rels", parts + "</Relationships>");
        if (withSheetPart) {
            archive.add("xl/worksheets/sheet1.xml", sheet);
        }
        return archive.toString(0);
    }
};

/// The sheet of a hand-written workbook with these rows inside <sheetData>.
inline std::string sheetWith(const std::string &rows)
{
    return "<worksheet><sheetData>" + rows + "</sheetData></worksheet>";
}

} // namespace psi::xlsx::test
