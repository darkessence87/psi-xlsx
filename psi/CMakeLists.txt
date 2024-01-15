include_directories(
    ${psi_tools_dir}/psi/include
    include
    src
)

link_directories(
    ${psi_shared_dir}/build/bin/${CMAKE_BUILD_TYPE}
    ${psi_tools_dir}/build/bin/${CMAKE_BUILD_TYPE}
)

set (SOURCES
    src/psi/xlsx/XlsxParser.cpp
)

add_library(psi-xlsx ${SOURCES})

set(TEST_SRC
    tests/XlsxParserTests.cpp
    tests/XTypesTests.cpp
)
psi_make_tests("Xlsx" "${TEST_SRC}" "psi-xlsx")
add_custom_command(TARGET PSI_TEST_Xlsx POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_LIST_DIR}/tests/test_data ${BUILD_OUT})

# psi_make_examples("1_XlsxExamples" "examples/1_XlsxExamples.cpp" "psi-xlsx;psi-logger;psi-shared")
psi_make_examples("1_XlsxExamples" "examples/1_XlsxExamples.cpp" "psi-xlsx")