#include "psi/xlsx/XlsxParser.h"

#include <fstream>

#include "psi/tools/Tools.h"

#include <iostream>
#include <sstream>
#define LOG_ERROR_STATIC(x)                                                                                            \
    do {                                                                                                               \
        std::cerr << x << std::endl;                                                                                   \
    } while (0)

namespace psi::xlsx {

XTree XlsxParser::loadFromFile(const std::string &fName)
{
    std::ifstream f(fName);
    if (!f.is_open()) {
        LOG_ERROR_STATIC("Could not open fName: " << fName);
        return {};
    }

    if (f.eof()) {
        LOG_ERROR_STATIC("File is empty, fName: " << fName);
        f.close();
        return {};
    }

    // auto xtree = parse(f);
    f.close();

    return XTree();
}

XTree XlsxParser::loadFromFile(const std::wstring &fName)
{
    std::ifstream f(fName);
    if (!f.is_open()) {
        LOG_ERROR_STATIC("Could not open fName: " << tools::wstring_to_utf8(fName));
        return {};
    }

    if (f.eof()) {
        LOG_ERROR_STATIC("File is empty, fName: " << tools::wstring_to_utf8(fName));
        f.close();
        return {};
    }

    // auto xtree = parse(f);
    f.close();

    return XTree();
}

XTree XlsxParser::loadFromString(const std::string &str)
{
    std::istringstream ss(str, std::ios_base::binary);
    // return parse(ss);
    return XTree();
}

} // namespace psi::xlsx