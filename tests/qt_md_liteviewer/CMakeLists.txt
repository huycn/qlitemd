# Headless tests for qt_md_liteviewer. App sources are compiled in directly,
# like tests/qt_md_observatory; keep the lists in sync with
# apps/qt_md_liteviewer/CMakeLists.txt.
set(_liteviewer_dir ${PROJECT_SOURCE_DIR}/apps/qt_md_liteviewer)

# Pure logic: no widgets, no rendering.
add_unit_test(
    NAME test_liteviewer_logic
    SOURCES document_files_test.cpp
            link_target_test.cpp
            recent_files_test.cpp
            ${_liteviewer_dir}/document_files.cpp
            ${_liteviewer_dir}/link_target.cpp
            ${_liteviewer_dir}/recent_files.cpp
    QT_MODULES Core
    INCLUDES ${_liteviewer_dir}
    LABELS MARKDOWN
)

# Windows and the app, rendering offscreen.
add_unit_test(
    NAME test_liteviewer_app
    SOURCES liteviewer_app_test.cpp
            ${_liteviewer_dir}/document_files.cpp
            ${_liteviewer_dir}/link_target.cpp
            ${_liteviewer_dir}/liteviewer_app.cpp
            ${_liteviewer_dir}/liteviewer_window.cpp
            ${_liteviewer_dir}/recent_files.cpp
    LIBS qlitemd::markdown_view
    QT_MODULES Widgets Test
    INCLUDES ${_liteviewer_dir}
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_liteviewer_app PROPERTIES TIMEOUT 120)
