#include "psi/xlsx/XSheet.h"

#include "Internal.h"

namespace psi::xlsx {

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

} // namespace psi::xlsx
