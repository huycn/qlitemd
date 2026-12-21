add_unit_test(
    NAME test_mdhtml
    SOURCES md_html_test.cpp
    LIBS qlitemd_mdhtml md4c
    INCLUDES ${PROJECT_SOURCE_DIR}/src/mdhtml
    LABELS MARKDOWN
)

add_unit_test(
    NAME test_mdhtml_math_extraction
    SOURCES md_math_extraction_test.cpp
    LIBS qlitemd_mdhtml md4c
    INCLUDES ${PROJECT_SOURCE_DIR}/src/mdhtml
    LABELS MARKDOWN
)

add_unit_test(
    NAME test_mdhtml_code_block
    SOURCES md_code_block_test.cpp
    LIBS qlitemd_mdhtml md4c
    INCLUDES ${PROJECT_SOURCE_DIR}/src/mdhtml
    LABELS MARKDOWN
)

add_unit_test(
    NAME test_mdhtml_heading
    SOURCES md_heading_test.cpp
    LIBS qlitemd_mdhtml md4c
    INCLUDES ${PROJECT_SOURCE_DIR}/src/mdhtml
    LABELS MARKDOWN
)

add_unit_test(
    NAME test_mdhtml_js_runtime
    SOURCES md_js_runtime_test.cpp
    LIBS qlitemd_mdhtml qjs
    INCLUDES ${PROJECT_SOURCE_DIR}/src/mdhtml
    LABELS MARKDOWN
)
# One case evaluates an endless loop; a broken interrupt must not hang CI.
set_tests_properties(test_mdhtml_js_runtime PROPERTIES TIMEOUT 30)

add_unit_test(
    NAME test_mdhtml_highlight
    SOURCES md_highlight_test.cpp
    LIBS qlitemd_mdhtml md4c
    INCLUDES ${PROJECT_SOURCE_DIR}/src/mdhtml
    LABELS MARKDOWN
)

add_unit_test(
    NAME test_mdhtml_svg
    SOURCES md_svg_test.cpp
    LIBS qlitemd_mdhtml md4c
    INCLUDES ${PROJECT_SOURCE_DIR}/src/mdhtml
    LABELS MARKDOWN
)

add_unit_test(
    NAME test_md_block_model
    SOURCES md_block_model_test.cpp
    LIBS qlitemd_mdhtml md4c
    INCLUDES ${PROJECT_SOURCE_DIR}/src/mdhtml
    LABELS MARKDOWN
)

add_unit_test(
    NAME test_mdhtml_font_metrics
    SOURCES md_font_metrics_test.cpp
    LIBS qlitemd_mdhtml md4c
    INCLUDES ${PROJECT_SOURCE_DIR}/src/mdhtml
    LABELS MARKDOWN
)

add_unit_test(
    NAME test_mdhtml_formula
    SOURCES md_formula_test.cpp
    LIBS qlitemd_mdhtml md4c
    INCLUDES ${PROJECT_SOURCE_DIR}/src/mdhtml
    LABELS MARKDOWN
)
set_tests_properties(test_mdhtml_formula PROPERTIES TIMEOUT 120)

add_unit_test(
    NAME test_mdhtml_mermaid
    SOURCES md_mermaid_test.cpp
    LIBS qlitemd_mdhtml md4c
    INCLUDES ${PROJECT_SOURCE_DIR}/src/mdhtml
    LABELS MARKDOWN
)
set_tests_properties(test_mdhtml_mermaid PROPERTIES TIMEOUT 120)

add_unit_test(
    NAME test_mdhtml_pipeline
    SOURCES md_pipeline_test.cpp
    LIBS qlitemd_mdhtml md4c
    INCLUDES ${PROJECT_SOURCE_DIR}/src/mdhtml
    LABELS MARKDOWN
)
set_tests_properties(test_mdhtml_pipeline PROPERTIES TIMEOUT 120)
