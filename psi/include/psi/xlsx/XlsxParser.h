#pragma once

#include "XTree.h"

#include <string>

namespace psi::xlsx {

/**
 * @brief 
 * 
 */
class XlsxParser
{
public:
    /**
     * @brief 
     * 
     * @param fName 
     * @return XTree 
     */
    static XTree loadFromFile(const std::string &fName);

    /**
     * @brief 
     * 
     * @param fName 
     * @return XTree 
     */
    static XTree loadFromFile(const std::wstring &fName);

    /**
     * @brief 
     * 
     * @param str 
     * @return XTree 
     */
    static XTree loadFromString(const std::string &str);
};

} // namespace psi::xlsx