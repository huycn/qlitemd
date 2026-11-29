# Headless tests for qt_md_liteviewer. App sources are compiled in directly,
# like tests/qt_md_observatory.
add_unit_test(
    NAME test_liteviewer_app
    SOURCES liteviewer_app_test.cpp
            ${PROJECT_SOURCE_DIR}/apps/qt_md_liteviewer/liteviewer_app.cpp
            ${PROJECT_SOURCE_DIR}/apps/qt_md_liteviewer/liteviewer_window.cpp
    LIBS qlitemd::markdown_view
    QT_MODULES Widgets Test
    INCLUDES
        ${PROJECT_SOURCE_DIR}/apps/qt_md_liteviewer
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_liteviewer_app PROPERTIES TIMEOUT 120)
