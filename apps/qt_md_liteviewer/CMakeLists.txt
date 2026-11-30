set(TARGET_NAME "qt_md_liteviewer")

# Keep in sync with tests/qt_md_liteviewer/CMakeLists.txt, which compiles the
# same sources (minus main.cpp); that directory is configured first.
set(ALL_SRCS
    main.cpp
    document_files.cpp
    document_files.h
    find_bar.cpp
    find_bar.h
    handoff_message.cpp
    handoff_message.h
    instance_security.cpp
    instance_security.h
    link_target.cpp
    link_target.h
    liteviewer_app.cpp
    liteviewer_app.h
    liteviewer_window.cpp
    liteviewer_window.h
    outline_dock.cpp
    outline_dock.h
    outline_tree.cpp
    outline_tree.h
    recent_files.cpp
    recent_files.h
    single_instance.cpp
    single_instance.h
    theme_follower.cpp
    theme_follower.h
    window_placement.cpp
    window_placement.h
)

if(WIN32)
    list(APPEND ALL_SRCS win_pipe_security.cpp win_pipe_security.h)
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
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Core
)

set_target_properties(${TARGET_NAME} PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
    OUTPUT_NAME mdview
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin"
)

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

# No configure_run_script(): its template launches ./${TARGET_NAME} (not the
# mdview OUTPUT_NAME) and cds into bin/, which breaks relative file arguments.
