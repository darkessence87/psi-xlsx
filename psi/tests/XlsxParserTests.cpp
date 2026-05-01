#include "psi/test/TestHelper.h"
#include "psi/test/psi_mock.h"
#include "psi/test/psi_test.h"

#define private public
#include "psi/xlsx/XlsxParser.h"
#undef private

#include <fstream>
#include <iostream>
#include <stack>

using namespace psi::xlsx;
using namespace psi::test;

TEST(XlsxParserTests, loadFromFile_test1)
{
    auto tree = XlsxParser::loadFromFile("test.xlsx");
}

TEST(XlsxParserTests, loadFromFile_test2)
{
    std::ifstream f("test2_expected.xlsx");
    if (!f.is_open()) {
        std::cout << "[skip] test2_expected.xlsx not available" << std::endl;
        return;
    }
    std::string expectedTree;
    f.seekg(0, std::ios::end);
    expectedTree.reserve(f.tellg());
    f.seekg(0, std::ios::beg);
    expectedTree.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    auto tree2 = XlsxParser::loadFromFile("test2_expected.xlsx");
}

TEST(XlsxParserTests, loadFromFile_test3)
{
    std::ifstream f("test3_expected.xlsx");
    if (!f.is_open()) {
        std::cout << "[skip] test3_expected.xlsx not available" << std::endl;
        return;
    }
    std::string expectedTree;
    f.seekg(0, std::ios::end);
    expectedTree.reserve(f.tellg());
    f.seekg(0, std::ios::beg);
    expectedTree.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    auto tree2 = XlsxParser::loadFromFile("test3_expected.xlsx");
}

TEST(XlsxParserTests, loadFromFile_test4)
{
    std::ifstream f("test4_expected.xlsx");
    if (!f.is_open()) {
        std::cout << "[skip] test4_expected.xlsx not available" << std::endl;
        return;
    }
    std::string expectedTree;
    f.seekg(0, std::ios::end);
    expectedTree.reserve(f.tellg());
    f.seekg(0, std::ios::beg);
    expectedTree.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    auto tree2 = XlsxParser::loadFromFile("test4_expected.xlsx");
}

TEST(XlsxParserTests, loadFromString)
{
    const std::string src = "";
    auto head = XlsxParser::loadFromString(src);
}
