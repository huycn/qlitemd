# Headless tests for qt_md_liteviewer. App sources are compiled in directly,
# like tests/qt_md_observatory; keep the lists in sync with
# apps/qt_md_liteviewer/CMakeLists.txt.
set(_liteviewer_dir ${PROJECT_SOURCE_DIR}/apps/qt_md_liteviewer)

if(WIN32)
    set(_liteviewer_platform_srcs ${_liteviewer_dir}/win_pipe_security.cpp)
else()
    set(_liteviewer_platform_srcs "")
endif()
set(_liteviewer_app_qt_modules Widgets PrintSupport Svg Test)
set(_liteviewer_portal_srcs "")
if(QLITEMD_LITEVIEWER_PORTAL)
    list(APPEND _liteviewer_app_qt_modules DBus)
    set(_liteviewer_portal_srcs ${_liteviewer_dir}/portal_color_scheme.cpp
                                ${_liteviewer_dir}/portal_color_scheme.h)
endif()

# Pure logic: no widgets, no rendering.
add_unit_test(
    NAME test_liteviewer_logic
    SOURCES document_files_test.cpp
            handoff_message_test.cpp
            link_target_test.cpp
            outline_tree_test.cpp
            reading_history_test.cpp
            recent_files_test.cpp
            window_placement_test.cpp
            ${_liteviewer_dir}/document_files.cpp
            ${_liteviewer_dir}/handoff_message.cpp
            ${_liteviewer_dir}/link_target.cpp
            ${_liteviewer_dir}/outline_tree.cpp
            ${_liteviewer_dir}/reading_history.cpp
            ${_liteviewer_dir}/recent_files.cpp
            ${_liteviewer_dir}/window_placement.cpp
    QT_MODULES Core
    INCLUDES ${_liteviewer_dir}
    LABELS MARKDOWN
)

# Single-instance hand-off over a real QLocalServer, with a unique name per
# test so it never meets a running qtmdview.
add_unit_test(
    NAME test_liteviewer_instance
    SOURCES instance_security_test.cpp
            single_instance_test.cpp
            ${_liteviewer_dir}/document_files.cpp
            ${_liteviewer_dir}/handoff_message.cpp
            ${_liteviewer_dir}/instance_security.cpp
            ${_liteviewer_dir}/single_instance.cpp
            ${_liteviewer_platform_srcs}
    QT_MODULES Core Network
    INCLUDES ${_liteviewer_dir}
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_liteviewer_instance PROPERTIES TIMEOUT 60)
if(WIN32)
    target_link_libraries(test_liteviewer_instance PRIVATE advapi32)
endif()

# Windows and the app, rendering offscreen.
add_unit_test(
    NAME test_liteviewer_app
    SOURCES liteviewer_app_test.cpp
            liteviewer_settings_test.cpp
            theme_follower_test.cpp
            ${_liteviewer_dir}/document_files.cpp
            ${_liteviewer_dir}/find_bar.cpp
            ${_liteviewer_dir}/fonts_dialog.cpp
            ${_liteviewer_dir}/handoff_message.cpp
            ${_liteviewer_dir}/link_target.cpp
            ${_liteviewer_dir}/liteviewer_app.cpp
            ${_liteviewer_dir}/liteviewer_settings.cpp
            ${_liteviewer_dir}/liteviewer_window.cpp
            ${_liteviewer_dir}/outline_dock.cpp
            ${_liteviewer_dir}/outline_tree.cpp
            ${_liteviewer_dir}/reading_history.cpp
            ${_liteviewer_dir}/recent_files.cpp
            ${_liteviewer_dir}/svg_icons.cpp
            ${_liteviewer_dir}/theme_follower.cpp
            ${_liteviewer_dir}/window_placement.cpp
            ${_liteviewer_portal_srcs}
            ${_liteviewer_dir}/resources/liteviewer.qrc
    LIBS qlitemd::markdown_view
    QT_MODULES ${_liteviewer_app_qt_modules}
    INCLUDES ${_liteviewer_dir}
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_liteviewer_app PROPERTIES TIMEOUT 120)
set_target_properties(test_liteviewer_app PROPERTIES AUTORCC ON)
target_compile_definitions(test_liteviewer_app PRIVATE
    QLITEMD_VERSION="${PROJECT_VERSION}")
if(QLITEMD_LITEVIEWER_PORTAL)
    target_compile_definitions(test_liteviewer_app PRIVATE
        QLITEMD_LITEVIEWER_PORTAL)
endif()
