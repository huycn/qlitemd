set(TARGET_NAME "qt_md_liteviewer")

# Keep in sync with tests/qt_md_liteviewer/CMakeLists.txt, which compiles the
# same sources (minus main.cpp); that directory is configured first.
set(ALL_SRCS
    main.cpp
    document_files.cpp
    document_files.h
    link_target.cpp
    link_target.h
    liteviewer_app.cpp
    liteviewer_app.h
    liteviewer_window.cpp
    liteviewer_window.h
    recent_files.cpp
    recent_files.h
)

add_executable(${TARGET_NAME} WIN32 ${ALL_SRCS})

target_include_directories(${TARGET_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(${TARGET_NAME} PRIVATE
    qlitemd::markdown_view
    Qt${QT_VERSION_MAJOR}::Widgets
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

if(MSVC)
    target_compile_options(${TARGET_NAME} PRIVATE /utf-8 /W4 /WX- /EHsc)
endif()
if(TARGET qlitemd_runtime_dlls)
    add_dependencies(${TARGET_NAME} qlitemd_runtime_dlls)
endif()

# No configure_run_script(): its template launches ./${TARGET_NAME} (not the
# mdview OUTPUT_NAME) and cds into bin/, which breaks relative file arguments.
