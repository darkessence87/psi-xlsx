#pragma once

#include "psi/xlsx/XTypes.h"

#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace psi::xlsx::detail {

/**
 * @brief The part styles.xml of a workbook that is written: the fonts, the fills, the borders,
 * the number formats and the cell formats made of them, each kept once however many cells and
 * sheets use it.
 *
 * A cell holds the number of its cell format. The first four are always there: plain, date,
 * date with time, time.
 */
class StyleTable final
{
public:
    /// What the value of a cell asks of its format.
    enum Kind : uint8_t
    {
        PLAIN,
        DATE,
        DATE_TIME,
        TIME,
        KINDS
    };

    StyleTable();

    /**
     * @brief The number of the cell format for a cell
     *
     * @param style the style of the cell, nullptr for a plain one
     * @param kind what its value is; a number format of the style comes before it
     */
    size_t format(const XStyle *style, Kind kind);

    std::string toXml() const;

private:
    using FontKey = std::tuple<std::string, std::string, bool, bool>;
    /// The numbers of the number format, the font, the fill, the border, and the alignment.
    using FormatKey = std::tuple<size_t, size_t, size_t, size_t, uint8_t, uint8_t, uint8_t, bool>;

    size_t numberFormat(const std::string &code);
    size_t font(const XFont &font);
    size_t fill(const XColor &color);
    size_t border(const XBorder &border);

private:
    /// The formats a workbook defines itself, by their text; their numbers start at 164.
    std::map<std::string, size_t> m_numberFormats;
    std::vector<const std::string *> m_numberFormatList;
    std::map<FontKey, size_t> m_fonts;
    std::vector<const FontKey *> m_fontList;
    std::map<uint32_t, size_t> m_fills;
    std::vector<uint32_t> m_fillList;
    std::map<uint32_t, size_t> m_borders;
    std::vector<XBorder> m_borderList;
    std::map<FormatKey, size_t> m_formats;
    std::vector<const FormatKey *> m_formatList;
};

} // namespace psi::xlsx::detail
