#include "TestHelper.h"
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#define private public
#include "psi/xlsx/XlsxParser.h"
#undef private

#include <fstream>
#include <stack>

using namespace ::testing;
using namespace psi::xlsx;
using namespace psi::test;

TEST(XlsxParserTests, loadFromFile_test1)
{
    auto tree = XlsxParser::loadFromFile("test.xlsx");
}

TEST(XlsxParserTests, loadFromFile_test2)
{
    std::ifstream f("test2_expected.xlsx");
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
