#include "psi/xlsx/XlsxParser.h"

#include <iostream>

using namespace psi::xlsx;

int main()
{
    auto xtree = XlsxParser::loadFromFile("test.xlsx");
}