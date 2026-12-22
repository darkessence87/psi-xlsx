#include "psi/xlsx/XSheet.h"

#include "Internal.h"

#include <cmath>

namespace psi::xlsx {

namespace {

/// Whether a size is a number from 0 to @p limit.
bool isSize(double value, double limit) noexcept
{
    return std::isfinite(value) && value >= 0 && value <= limit;
}

bool isAccepted(const XStyle &style) noexcept
{
    const auto isLine = [](XBorderLine line) { return line <= XBorderLine::DOUBLE; };
    return style.alignment.rotation <= 90 && style.alignment.horizontal <= XHorizontal::RIGHT && style.alignment.vertical <= XVertical::TOP
           && isLine(style.border.left) && isLine(style.border.right) && isLine(style.border.top) && isLine(style.border.bottom)
           && isSize(style.font.size, XSheet::MAX_ROW_HEIGHT);
}

/// The corners of "B2:G2". @return false if there is no colon or a corner is no name of a cell.
bool parseRange(std::string_view range, XSheet::Merge &corners)
{
    const size_t colon = range.find(':');
    return colon != std::string_view::npos && XSheet::fromRef(range.substr(0, colon), corners.firstRow, corners.firstColumn)
           && XSheet::fromRef(range.substr(colon + 1), corners.lastRow, corners.lastColumn);
}

/// The text that is the same for equal styles and for no others.
std::string keyOf(const XStyle &style)
{
    std::string key;
    key.reserve(24 + style.font.name.size() + style.numberFormat.size());
    key.push_back(style.fill ? '1' : '0');
    if (style.fill) {
        key.push_back(static_cast<char>(style.fill->red));
        key.push_back(static_cast<char>(style.fill->green));
        key.push_back(static_cast<char>(style.fill->blue));
    }
    key.push_back(static_cast<char>('0' + (style.font.bold ? 1 : 0) + (style.font.italic ? 2 : 0)));
    key.push_back(static_cast<char>(style.border.left));
    key.push_back(static_cast<char>(style.border.right));
    key.push_back(static_cast<char>(style.border.top));
    key.push_back(static_cast<char>(style.border.bottom));
    key.push_back(static_cast<char>(style.alignment.horizontal));
    key.push_back(static_cast<char>(style.alignment.vertical));
    key.push_back(static_cast<char>(style.alignment.rotation));
    key.push_back(style.alignment.wrap ? '1' : '0');
    key.append(detail::formatNumber(style.font.size));
    key.push_back('\0');
    key.append(style.font.name);
    key.push_back('\0');
    key.append(style.numberFormat);
    return key;
}

} // namespace

XSheet::XSheet(std::string name)
    : m_name(std::move(name))
{
}

std::string XSheet::toRef(uint32_t row, uint32_t column)
{
    if (row >= MAX_ROWS || column >= MAX_COLUMNS) {
        return {};
    }
    std::string ref;
    for (uint32_t n = column + 1; n > 0; n = (n - 1) / 26) {
        ref.insert(ref.begin(), static_cast<char>('A' + (n - 1) % 26));
    }
    ref += std::to_string(row + 1);
    return ref;
}

bool XSheet::fromRef(std::string_view ref, uint32_t &row, uint32_t &column)
{
    size_t at = 0;
    if (at < ref.size() && ref[at] == '$') {
        ++at;
    }
    uint64_t letters = 0;
    size_t count = 0;
    for (; at < ref.size(); ++at, ++count) {
        const char c = static_cast<char>(ref[at] | 0x20);
        if (c < 'a' || c > 'z' || ref[at] == '@' || ref[at] == '`') {
            break;
        }
        letters = letters * 26 + static_cast<uint64_t>(c - 'a' + 1);
        if (letters > MAX_COLUMNS) {
            return false;
        }
    }
    if (count == 0) {
        return false;
    }
    if (at < ref.size() && ref[at] == '$') {
        ++at;
    }
    if (at >= ref.size() || ref[at] == '0') {
        return false;
    }
    uint64_t digits = 0;
    for (; at < ref.size(); ++at) {
        if (ref[at] < '0' || ref[at] > '9') {
            return false;
        }
        digits = digits * 10 + static_cast<uint64_t>(ref[at] - '0');
        if (digits > MAX_ROWS) {
            return false;
        }
    }
    row = static_cast<uint32_t>(digits - 1);
    column = static_cast<uint32_t>(letters - 1);
    return true;
}

const std::string &XSheet::name() const
{
    return m_name;
}

const XSheet::DataType &XSheet::cells() const
{
    return m_cells;
}

uint32_t XSheet::rowCount() const
{
    return m_cells.empty() ? 0 : m_cells.rbegin()->first.first + 1;
}

uint32_t XSheet::columnCount() const
{
    uint32_t count = 0;
    for (const auto &[place, cell] : m_cells) {
        if (place.second >= count) {
            count = place.second + 1;
        }
    }
    return count;
}

const XCell *XSheet::at(uint32_t row, uint32_t column) const
{
    const auto itr = m_cells.find({row, column});
    return itr == m_cells.end() ? nullptr : &itr->second;
}

const XCell *XSheet::at(std::string_view ref) const
{
    uint32_t row = 0;
    uint32_t column = 0;
    return fromRef(ref, row, column) ? at(row, column) : nullptr;
}

bool XSheet::isEmpty(uint32_t row, uint32_t column) const
{
    return at(row, column) == nullptr;
}

std::string XSheet::getString(uint32_t row, uint32_t column) const
{
    const XCell *cell = at(row, column);
    if (cell == nullptr) {
        return {};
    }
    struct Visitor {
        std::string operator()(XNull) const
        {
            return {};
        }
        std::string operator()(XNumber value) const
        {
            return detail::formatNumber(value);
        }
        std::string operator()(const XString &value) const
        {
            return value;
        }
        std::string operator()(bool value) const
        {
            return value ? "TRUE" : "FALSE";
        }
        std::string operator()(const XDate &value) const
        {
            return value.toString();
        }
        std::string operator()(const XError &value) const
        {
            return value.code;
        }
    };
    return std::visit(Visitor {}, cell->value);
}

double XSheet::getNumber(uint32_t row, uint32_t column) const
{
    const XCell *cell = at(row, column);
    if (cell == nullptr) {
        return 0;
    }
    if (const auto *number = std::get_if<XNumber>(&cell->value)) {
        return *number;
    }
    if (const auto *date = std::get_if<XDate>(&cell->value)) {
        return date->serial;
    }
    if (const auto *flag = std::get_if<bool>(&cell->value)) {
        return *flag ? 1 : 0;
    }
    if (const auto *text = std::get_if<XString>(&cell->value)) {
        double value = 0;
        return detail::parseNumber(*text, value) ? value : 0;
    }
    return 0;
}

bool XSheet::getBool(uint32_t row, uint32_t column) const
{
    const XCell *cell = at(row, column);
    if (cell == nullptr) {
        return false;
    }
    if (const auto *flag = std::get_if<bool>(&cell->value)) {
        return *flag;
    }
    if (const auto *number = std::get_if<XNumber>(&cell->value)) {
        return *number != 0;
    }
    return false;
}

std::string XSheet::getFormula(uint32_t row, uint32_t column) const
{
    const XCell *cell = at(row, column);
    return cell == nullptr ? std::string() : cell->formula;
}

XCell *XSheet::cellFor(uint32_t row, uint32_t column)
{
    if (row >= MAX_ROWS || column >= MAX_COLUMNS) {
        return nullptr;
    }
    const Place place {row, column};
    // cells mostly come in order, row by row: behind the last one no search is needed
    if (m_cells.empty() || m_cells.rbegin()->first < place) {
        return &m_cells.emplace_hint(m_cells.end(), place, XCell {})->second;
    }
    return &m_cells[place];
}

bool XSheet::set(uint32_t row, uint32_t column, XValue value)
{
    if (row >= MAX_ROWS || column >= MAX_COLUMNS) {
        return false;
    }
    if (std::holds_alternative<XNull>(value)) {
        m_cells.erase({row, column});
        return true;
    }
    XCell *cell = cellFor(row, column);
    cell->value = std::move(value);
    cell->formula.clear();
    return true;
}

bool XSheet::setString(uint32_t row, uint32_t column, std::string_view value)
{
    return set(row, column, XValue(std::in_place_type<XString>, value));
}

bool XSheet::setNumber(uint32_t row, uint32_t column, double value)
{
    return set(row, column, XValue(std::in_place_type<XNumber>, value));
}

bool XSheet::setBool(uint32_t row, uint32_t column, bool value)
{
    return set(row, column, XValue(std::in_place_type<bool>, value));
}

bool XSheet::setDate(uint32_t row, uint32_t column, XDate value)
{
    return set(row, column, XValue(std::in_place_type<XDate>, value));
}

bool XSheet::setFormula(uint32_t row, uint32_t column, std::string_view formula)
{
    if (row >= MAX_ROWS || column >= MAX_COLUMNS) {
        return false;
    }
    if (formula.empty()) {
        const auto itr = m_cells.find({row, column});
        if (itr != m_cells.end()) {
            itr->second.formula.clear();
            if (std::holds_alternative<XNull>(itr->second.value)) {
                m_cells.erase(itr);
            }
        }
        return true;
    }
    cellFor(row, column)->formula.assign(formula);
    return true;
}

bool XSheet::remove(uint32_t row, uint32_t column)
{
    return m_cells.erase({row, column}) != 0;
}

void XSheet::clear()
{
    m_cells.clear();
    m_merges.clear();
    m_styles.clear();
    m_styleNumbers.clear();
    m_styledCells.clear();
    m_columnWidths.clear();
    m_rowHeights.clear();
    m_frozen = {0, 0};
}

const std::vector<XSheet::Merge> &XSheet::merges() const
{
    return m_merges;
}

bool XSheet::merge(uint32_t firstRow, uint32_t firstColumn, uint32_t lastRow, uint32_t lastColumn)
{
    if (lastRow >= MAX_ROWS || lastColumn >= MAX_COLUMNS || firstRow > lastRow || firstColumn > lastColumn
        || (firstRow == lastRow && firstColumn == lastColumn)) {
        return false;
    }
    m_merges.push_back({firstRow, firstColumn, lastRow, lastColumn});
    return true;
}

bool XSheet::merge(std::string_view range)
{
    Merge corners;
    return parseRange(range, corners) && merge(corners.firstRow, corners.firstColumn, corners.lastRow, corners.lastColumn);
}

bool XSheet::setStyle(std::string_view range, const XStyle &style)
{
    Merge corners;
    if (range.find(':') == std::string_view::npos) {
        return fromRef(range, corners.firstRow, corners.firstColumn) && setStyle(corners.firstRow, corners.firstColumn, style);
    }
    return parseRange(range, corners) && setStyle(corners.firstRow, corners.firstColumn, corners.lastRow, corners.lastColumn, style);
}

const std::vector<XStyle> &XSheet::styles() const
{
    return m_styles;
}

const XSheet::StyleMap &XSheet::styledCells() const
{
    return m_styledCells;
}

const XStyle *XSheet::style(uint32_t row, uint32_t column) const
{
    const auto itr = m_styledCells.find({row, column});
    return itr == m_styledCells.end() ? nullptr : &m_styles[itr->second];
}

XStyle XSheet::styleFor(uint32_t row, uint32_t column) const
{
    const XStyle *current = style(row, column);
    return current == nullptr ? XStyle {} : *current;
}

bool XSheet::setStyle(uint32_t row, uint32_t column, const XStyle &style)
{
    return setStyle(row, column, row, column, style);
}

bool XSheet::setStyle(uint32_t firstRow, uint32_t firstColumn, uint32_t lastRow, uint32_t lastColumn, const XStyle &style)
{
    if (lastRow >= MAX_ROWS || lastColumn >= MAX_COLUMNS || firstRow > lastRow || firstColumn > lastColumn || !isAccepted(style)) {
        return false;
    }
    if (style == XStyle {}) {
        for (uint32_t row = firstRow; row <= lastRow; ++row) {
            m_styledCells.erase(m_styledCells.lower_bound({row, firstColumn}), m_styledCells.upper_bound({row, lastColumn}));
        }
        return true;
    }

    // equal styles are kept once: a sheet has many cells and few ways they look
    const auto [known, added] = m_styleNumbers.try_emplace(keyOf(style), m_styles.size());
    if (added) {
        m_styles.push_back(style);
    }
    const size_t number = known->second;
    for (uint32_t row = firstRow; row <= lastRow; ++row) {
        for (uint32_t column = firstColumn; column <= lastColumn; ++column) {
            const Place place {row, column};
            // as with the cells: behind the last one no search is needed
            if (m_styledCells.empty() || m_styledCells.rbegin()->first < place) {
                m_styledCells.emplace_hint(m_styledCells.end(), place, number);
            } else {
                m_styledCells[place] = number;
            }
        }
    }
    return true;
}

bool XSheet::setFill(uint32_t row, uint32_t column, XColor color)
{
    XStyle changed = styleFor(row, column);
    changed.fill = color;
    return setStyle(row, column, changed);
}

bool XSheet::setFont(uint32_t row, uint32_t column, const XFont &font)
{
    XStyle changed = styleFor(row, column);
    changed.font = font;
    return setStyle(row, column, changed);
}

bool XSheet::setBorder(uint32_t row, uint32_t column, const XBorder &border)
{
    XStyle changed = styleFor(row, column);
    changed.border = border;
    return setStyle(row, column, changed);
}

bool XSheet::setAlignment(uint32_t row, uint32_t column, const XAlignment &alignment)
{
    XStyle changed = styleFor(row, column);
    changed.alignment = alignment;
    return setStyle(row, column, changed);
}

bool XSheet::setNumberFormat(uint32_t row, uint32_t column, std::string_view format)
{
    XStyle changed = styleFor(row, column);
    changed.numberFormat.assign(format);
    return setStyle(row, column, changed);
}

bool XSheet::removeStyle(uint32_t row, uint32_t column)
{
    return m_styledCells.erase({row, column}) != 0;
}

const XSheet::SizeMap &XSheet::columnWidths() const
{
    return m_columnWidths;
}

double XSheet::columnWidth(uint32_t column) const
{
    const auto itr = m_columnWidths.find(column);
    return itr == m_columnWidths.end() ? 0 : itr->second;
}

bool XSheet::setColumnWidth(uint32_t column, double width)
{
    if (column >= MAX_COLUMNS || !isSize(width, MAX_COLUMN_WIDTH)) {
        return false;
    }
    if (width > 0) {
        m_columnWidths[column] = width;
    } else {
        m_columnWidths.erase(column);
    }
    return true;
}

const XSheet::SizeMap &XSheet::rowHeights() const
{
    return m_rowHeights;
}

double XSheet::rowHeight(uint32_t row) const
{
    const auto itr = m_rowHeights.find(row);
    return itr == m_rowHeights.end() ? 0 : itr->second;
}

bool XSheet::setRowHeight(uint32_t row, double height)
{
    if (row >= MAX_ROWS || !isSize(height, MAX_ROW_HEIGHT)) {
        return false;
    }
    if (height > 0) {
        m_rowHeights[row] = height;
    } else {
        m_rowHeights.erase(row);
    }
    return true;
}

XSheet::Place XSheet::frozen() const
{
    return m_frozen;
}

bool XSheet::freeze(uint32_t row, uint32_t column)
{
    if (row >= MAX_ROWS || column >= MAX_COLUMNS) {
        return false;
    }
    m_frozen = {row, column};
    return true;
}

bool XSheet::freeze(std::string_view ref)
{
    uint32_t row = 0;
    uint32_t column = 0;
    return fromRef(ref, row, column) && freeze(row, column);
}

} // namespace psi::xlsx
