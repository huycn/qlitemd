set(TARGET_NAME "qt_md_liteviewer")

# Keep in sync with tests/qt_md_liteviewer/CMakeLists.txt, which compiles the
# same sources (minus main.cpp); that directory is configured first.
set(ALL_SRCS
    main.cpp
    document_files.cpp
    document_files.h
    find_bar.cpp
    find_bar.h
    fonts_dialog.cpp
    fonts_dialog.h
    handoff_message.cpp
    handoff_message.h
    instance_security.cpp
    instance_security.h
    link_target.cpp
    link_target.h
    liteviewer_app.cpp
    liteviewer_app.h
    liteviewer_settings.cpp
    liteviewer_settings.h
    liteviewer_window.cpp
    liteviewer_window.h
    outline_dock.cpp
    outline_dock.h
    outline_tree.cpp
    outline_tree.h
    reading_history.cpp
    reading_history.h
    recent_files.cpp
    recent_files.h
    single_instance.cpp
    single_instance.h
    svg_icons.cpp
    svg_icons.h
    theme_follower.cpp
    theme_follower.h
    window_placement.cpp
    window_placement.h
    resources/liteviewer.qrc
)

if(WIN32)
    list(APPEND ALL_SRCS win_pipe_security.cpp win_pipe_security.h
        resources/qtmdview.rc)
endif()
# The desktop's dark/light preference from xdg-desktop-portal (Linux).
if(QLITEMD_LITEVIEWER_PORTAL)
    list(APPEND ALL_SRCS portal_color_scheme.cpp portal_color_scheme.h)
endif()

add_executable(${TARGET_NAME} WIN32 ${ALL_SRCS})

target_include_directories(${TARGET_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(${TARGET_NAME} PRIVATE
    qlitemd::markdown_view
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
    Qt${QT_VERSION_MAJOR}::PrintSupport
    Qt${QT_VERSION_MAJOR}::Svg
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Core
)

set_target_properties(${TARGET_NAME} PROPERTIES
    AUTOMOC ON
    AUTORCC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
    OUTPUT_NAME qtmdview
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin"
)

target_compile_definitions(${TARGET_NAME} PRIVATE
    QLITEMD_VERSION="${PROJECT_VERSION}")
if(QLITEMD_LITEVIEWER_PORTAL)
    target_link_libraries(${TARGET_NAME} PRIVATE Qt${QT_VERSION_MAJOR}::DBus)
    target_compile_definitions(${TARGET_NAME} PRIVATE QLITEMD_LITEVIEWER_PORTAL)
endif()
if(WIN32)
    # Pipe peer checks (OpenProcessToken, EqualSid).
    target_link_libraries(${TARGET_NAME} PRIVATE advapi32)
endif()
if(MSVC)
    target_compile_options(${TARGET_NAME} PRIVATE /utf-8 /W4 /WX- /EHsc)
endif()
if(TARGET qlitemd_runtime_dlls)
    add_dependencies(${TARGET_NAME} qlitemd_runtime_dlls)
endif()

# Installed layout: bin/qtmdview, with the native backends (.so) in lib/ on
# Linux. The build tree keeps them next to the executable ($ORIGIN).
if(NOT WIN32)
    set_target_properties(${TARGET_NAME} PROPERTIES
        INSTALL_RPATH "$ORIGIN/../lib;$ORIGIN")
endif()

if(QLITEMD_INSTALL)
    install(TARGETS ${TARGET_NAME}
        RUNTIME DESTINATION bin
        COMPONENT Runtime)
    if(WIN32)
        get_filename_component(_liteviewer_qt_prefix
            "${Qt${QT_VERSION_MAJOR}_DIR}/../../.." ABSOLUTE)
        find_program(QLITEMD_LITEVIEWER_WINDEPLOYQT
            NAMES windeployqt
            HINTS "${_liteviewer_qt_prefix}/bin")
        if(QLITEMD_LITEVIEWER_WINDEPLOYQT)
            install(CODE
                "execute_process(COMMAND \"${QLITEMD_LITEVIEWER_WINDEPLOYQT}\" --dir \"\${CMAKE_INSTALL_PREFIX}/bin\" \"\${CMAKE_INSTALL_PREFIX}/bin/qtmdview.exe\")"
                COMPONENT Runtime)
        endif()
    endif()
endif()

# Windows development launcher (Qt DLLs on PATH). The shared
# configure_run_script() template does not fit: it launches ./${TARGET_NAME}
# rather than the qtmdview OUTPUT_NAME and cds into bin/, which breaks relative
# file arguments. Linux resolves Qt through RPATH, so it needs none.
if(WIN32 AND QLITEMD_IS_TOP_LEVEL)
    get_filename_component(_liteviewer_qt_prefix
        "${Qt${QT_VERSION_MAJOR}_DIR}/../../.." ABSOLUTE)
    file(TO_NATIVE_PATH "${_liteviewer_qt_prefix}/bin" QT_BIN_DIR)
    file(TO_NATIVE_PATH "${_liteviewer_qt_prefix}/plugins" QT_PLUGINS_DIR)
    configure_file(run_qtmdview.bat.in
        "${PROJECT_BINARY_DIR}/bin/run_qtmdview.bat" @ONLY NEWLINE_STYLE CRLF)
    unset(QT_BIN_DIR)
    unset(QT_PLUGINS_DIR)
endif()
