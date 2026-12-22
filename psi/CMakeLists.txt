set(SOURCES
    src/psi/xlsx/Internal.cpp
    src/psi/xlsx/StyleTable.cpp
    src/psi/xlsx/XlsxParser.cpp
    src/psi/xlsx/XSheet.cpp
    src/psi/xlsx/XTree.cpp
    src/psi/xlsx/XTypes.cpp
)

set(target_lib "psi-xlsx")

add_library(${target_lib} STATIC ${SOURCES})
add_library(psi::xlsx ALIAS ${target_lib})

target_include_directories(${target_lib}
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/psi/xlsx
)

psi_config_target(${target_lib})

set(TEST_SRC
    tests/InternalTests.cpp
    tests/XlsxParserTests.cpp
    tests/XStyleTests.cpp
    tests/XTreeTests.cpp
)
psi_make_tests("Xlsx" "${TEST_SRC}" "${target_lib}")

if(${PSI_BUILD_TESTS})
    # the tests of the helpers use the headers that are not part of the interface
    target_include_directories(PSI_TEST_Xlsx PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/psi/xlsx)
    # into a folder of its own: other modules put their test data next to the tests too
    add_custom_command(TARGET PSI_TEST_Xlsx POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_LIST_DIR}/tests/test_data ${BUILD_OUT}/xlsx_test_data)
endif()

psi_make_examples("1_XlsxExamples" "examples/1_XlsxExamples.cpp" "${target_lib}")
