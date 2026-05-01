set(SOURCES
    src/psi/xlsx/XlsxParser.cpp
)

set(target_lib "psi-xlsx")

add_library(${target_lib} STATIC ${SOURCES})
add_library(psi::xlsx ALIAS ${target_lib})

target_include_directories(${target_lib}
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(${target_lib} psi-zip psi-tools)

psi_config_target(${target_lib})

set(TEST_SRC
    tests/XlsxParserTests.cpp
    tests/XTypesTests.cpp
)
psi_make_tests("Xlsx" "${TEST_SRC}" "${target_lib}")

if(${PSI_BUILD_TESTS})
    add_custom_command(TARGET PSI_TEST_Xlsx POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_LIST_DIR}/tests/test_data ${BUILD_OUT})
endif()

psi_make_examples("1_XlsxExamples" "examples/1_XlsxExamples.cpp" "${target_lib}")
