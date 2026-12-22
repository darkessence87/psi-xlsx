#include "StyleTable.h"

#include "Internal.h"

#include <charconv>
#include <string_view>

#pragma clang diagnostic ignored "-Wunsafe-buffer-usage"

namespace psi::xlsx::detail {

namespace {

constexpr size_t FIRST_OWN_NUMBER_FORMAT = 164;
constexpr size_t FORMAT_OF_KIND[StyleTable::KINDS] = {0, 14, 22, 21};
constexpr const char *DEFAULT_FONT = "Calibri";
constexpr const char *DEFAULT_FONT_SIZE = "11";

/// The formats every program knows by their number.
struct BuiltIn {
    std::string_view code;
    size_t id;
};
constexpr BuiltIn BUILT_IN[] = {
    {"General", 0}, {"0", 1}, {"0.00", 2}, {"#,##0", 3}, {"#,##0.00", 4}, {"0%", 9}, {"0.00%", 10}, {"0.00E+00", 11}, {"@", 49},
};

void appendNumber(std::string &out, size_t value)
{
    char buffer[24];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    out.append(buffer, result.ptr);
}

/// name="value" with a space before it.
void appendAttribute(std::string &out, const char *name, size_t value)
{
    out.push_back(' ');
    out.append(name).append("=\"");
    appendNumber(out, value);
    out.push_back('"');
}

/// Text as the value of an xml attribute.
void appendAttributeText(std::string &out, std::string_view text)
{
    size_t from = 0;
    while (from <= text.size()) {
        const size_t quote = text.find('"', from);
        if (quote == std::string_view::npos) {
            appendXml(out, text.substr(from));
            break;
        }
        appendXml(out, text.substr(from, quote - from));
        out.append("&quot;");
        from = quote + 1;
    }
}

void appendCount(std::string &out, const char *name, size_t count)
{
    out.push_back('<');
    out.append(name).append(" count=\"");
    appendNumber(out, count);
    out.append("\">");
}

void appendSide(std::string &out, const char *name, XBorderLine line)
{
    out.push_back('<');
    out.append(name);
    if (line == XBorderLine::NONE) {
        out.append("/>");
        return;
    }
    out.append(line == XBorderLine::DOUBLE ? " style=\"double\"" : " style=\"thin\"");
    out.append("><color auto=\"1\"/></").append(name).push_back('>');
}

uint32_t packed(const XBorder &border) noexcept
{
    return static_cast<uint32_t>(border.left) | static_cast<uint32_t>(border.right) << 8 | static_cast<uint32_t>(border.top) << 16
           | static_cast<uint32_t>(border.bottom) << 24;
}

} // namespace

StyleTable::StyleTable()
{
    // what a workbook must have, and the formats of the dates: their numbers are fixed
    font(XFont {});
    m_fillList = {0, 0}; // no fill, and the grey pattern a program expects as the second
    border(XBorder {});
    for (uint8_t kind = PLAIN; kind < KINDS; ++kind) {
        format(nullptr, static_cast<Kind>(kind));
    }
}

size_t StyleTable::numberFormat(const std::string &code)
{
    for (const BuiltIn &known : BUILT_IN) {
        if (known.code == code) {
            return known.id;
        }
    }
    const auto [itr, added] = m_numberFormats.try_emplace(code, FIRST_OWN_NUMBER_FORMAT + m_numberFormatList.size());
    if (added) {
        m_numberFormatList.push_back(&itr->first);
    }
    return itr->second;
}

size_t StyleTable::font(const XFont &font)
{
    const bool hasSize = font.size > 0;
    const auto [itr, added] = m_fonts.try_emplace(FontKey {font.name.empty() ? std::string(DEFAULT_FONT) : font.name,
                                                           hasSize ? formatNumber(font.size) : std::string(DEFAULT_FONT_SIZE), font.bold,
                                                           font.italic},
                                                  m_fontList.size());
    if (added) {
        m_fontList.push_back(&itr->first);
    }
    return itr->second;
}

size_t StyleTable::fill(const XColor &color)
{
    const uint32_t rgb = static_cast<uint32_t>(color.red) << 16 | static_cast<uint32_t>(color.green) << 8 | color.blue;
    const auto [itr, added] = m_fills.try_emplace(rgb, m_fillList.size());
    if (added) {
        m_fillList.push_back(rgb);
    }
    return itr->second;
}

size_t StyleTable::border(const XBorder &border)
{
    const auto [itr, added] = m_borders.try_emplace(packed(border), m_borderList.size());
    if (added) {
        m_borderList.push_back(border);
    }
    return itr->second;
}

size_t StyleTable::format(const XStyle *style, Kind kind)
{
    FormatKey key {FORMAT_OF_KIND[kind], 0, 0, 0, 0, 0, 0, false};
    if (style != nullptr) {
        if (!style->numberFormat.empty()) {
            std::get<0>(key) = numberFormat(style->numberFormat);
        }
        std::get<1>(key) = font(style->font);
        std::get<2>(key) = style->fill ? fill(*style->fill) : 0;
        std::get<3>(key) = border(style->border);
        std::get<4>(key) = static_cast<uint8_t>(style->alignment.horizontal);
        std::get<5>(key) = static_cast<uint8_t>(style->alignment.vertical);
        std::get<6>(key) = style->alignment.rotation;
        std::get<7>(key) = style->alignment.wrap;
    }
    const auto [itr, added] = m_formats.try_emplace(key, m_formatList.size());
    if (added) {
        m_formatList.push_back(&itr->first);
    }
    return itr->second;
}

std::string StyleTable::toXml() const
{
    std::string out;
    out.reserve(900 + m_fontList.size() * 70 + m_fillList.size() * 110 + m_borderList.size() * 220 + m_formatList.size() * 200);
    out.append("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
               "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">");

    if (!m_numberFormatList.empty()) {
        appendCount(out, "numFmts", m_numberFormatList.size());
        for (size_t i = 0; i < m_numberFormatList.size(); ++i) {
            out.append("<numFmt");
            appendAttribute(out, "numFmtId", FIRST_OWN_NUMBER_FORMAT + i);
            out.append(" formatCode=\"");
            appendAttributeText(out, *m_numberFormatList[i]);
            out.append("\"/>");
        }
        out.append("</numFmts>");
    }

    appendCount(out, "fonts", m_fontList.size());
    for (const FontKey *font : m_fontList) {
        out.append("<font>");
        if (std::get<2>(*font)) {
            out.append("<b/>");
        }
        if (std::get<3>(*font)) {
            out.append("<i/>");
        }
        out.append("<sz val=\"").append(std::get<1>(*font)).append("\"/><name val=\"");
        appendAttributeText(out, std::get<0>(*font));
        out.append("\"/></font>");
    }
    out.append("</fonts>");

    appendCount(out, "fills", m_fillList.size());
    out.append("<fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill>");
    for (size_t i = 2; i < m_fillList.size(); ++i) {
        static constexpr char HEX[] = "0123456789ABCDEF";
        out.append("<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FF");
        for (int shift = 20; shift >= 0; shift -= 4) {
            out.push_back(HEX[(m_fillList[i] >> shift) & 0xF]);
        }
        out.append("\"/><bgColor indexed=\"64\"/></patternFill></fill>");
    }
    out.append("</fills>");

    appendCount(out, "borders", m_borderList.size());
    for (const XBorder &border : m_borderList) {
        out.append("<border>");
        appendSide(out, "left", border.left);
        appendSide(out, "right", border.right);
        appendSide(out, "top", border.top);
        appendSide(out, "bottom", border.bottom);
        out.append("<diagonal/></border>");
    }
    out.append("</borders>");

    out.append("<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>");
    appendCount(out, "cellXfs", m_formatList.size());
    for (const FormatKey *format : m_formatList) {
        const auto &[number, font, fill, border, horizontal, vertical, rotation, wrap] = *format;
        out.append("<xf");
        appendAttribute(out, "numFmtId", number);
        appendAttribute(out, "fontId", font);
        appendAttribute(out, "fillId", fill);
        appendAttribute(out, "borderId", border);
        out.append(" xfId=\"0\"");
        if (number != 0) {
            out.append(" applyNumberFormat=\"1\"");
        }
        if (font != 0) {
            out.append(" applyFont=\"1\"");
        }
        if (fill != 0) {
            out.append(" applyFill=\"1\"");
        }
        if (border != 0) {
            out.append(" applyBorder=\"1\"");
        }
        if (horizontal == 0 && vertical == 0 && rotation == 0 && !wrap) {
            out.append("/>");
            continue;
        }
        out.append(" applyAlignment=\"1\"><alignment");
        static constexpr const char *HORIZONTAL[] = {"", "left", "center", "right"};
        static constexpr const char *VERTICAL[] = {"", "center", "top"};
        if (horizontal != 0) {
            out.append(" horizontal=\"").append(HORIZONTAL[horizontal]).push_back('"');
        }
        if (vertical != 0) {
            out.append(" vertical=\"").append(VERTICAL[vertical]).push_back('"');
        }
        if (rotation != 0) {
            appendAttribute(out, "textRotation", rotation);
        }
        if (wrap) {
            out.append(" wrapText=\"1\"");
        }
        out.append("/></xf>");
    }
    out.append("</cellXfs>");

    out.append("<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles></styleSheet>");
    return out;
}

} // namespace psi::xlsx::detail
