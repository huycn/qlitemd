set(TARGET_NAME qlitemd_markdown_view)

set(TARGET_SRCS
    html_escape.cpp
    html_escape.h
    markdown_fonts.cpp
    markdown_fonts.h
    markdown_render_context.cpp
    markdown_render_context.h
    markdown_render_context_internal.h
    markdown_theme.cpp
    markdown_theme.h
    markdown_types.h
    markdown_view.cpp
    markdown_view.h
    mermaid_svg_cleanup.cpp
    mermaid_svg_cleanup.h
    qt_md_font_metrics.cpp
    qt_md_font_metrics.h
    render_cache.cpp
    render_cache.h
    render_diagnostics.cpp
    render_diagnostics.h
    render_keys.cpp
    render_keys.h
    svg_rasterizer.cpp
    svg_rasterizer.h
)

set(MARKDOWN_RESOURCES markdown_res.qrc)
if(QT_VERSION_MAJOR EQUAL 6)
    qt_add_resources(MARKDOWN_RESOURCES_CPP ${MARKDOWN_RESOURCES})
else()
    qt5_add_resources(MARKDOWN_RESOURCES_CPP ${MARKDOWN_RESOURCES})
endif()

add_library(${TARGET_NAME} STATIC
    ${TARGET_SRCS}
    ${MARKDOWN_RESOURCES_CPP})
add_library(qlitemd::markdown_view ALIAS ${TARGET_NAME})

set_target_properties(${TARGET_NAME} PROPERTIES
    CXX_STANDARD 17
    AUTOMOC ON
    AUTOUIC ON
)

# Public headers use Qt types only; qlitehtml and the core stay private.
target_link_libraries(${TARGET_NAME}
    PUBLIC
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Core
    PRIVATE
    qlitehtml
    qlitemd_mdhtml
    Qt${QT_VERSION_MAJOR}::Svg
)
if(QLITEMD_SVG_BACKEND STREQUAL "resvg")
    target_link_libraries(${TARGET_NAME} PRIVATE qlitemd::resvg)
    target_compile_definitions(${TARGET_NAME} PRIVATE
        QLITEMD_SVG_BACKEND_RESVG=1)
else()
    # QtSvg cannot draw Mermaid's <style> and markers; clean the SVG first.
    target_compile_definitions(${TARGET_NAME} PRIVATE
        QLITEMD_MDHTML_SVG_QTSVG=1)
endif()

target_include_directories(${TARGET_NAME} PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

if(TARGET qlitemd_runtime_dlls)
    add_dependencies(${TARGET_NAME} qlitemd_runtime_dlls)
endif()

if(MSVC)
    # Public headers contain UTF-8 comments; consumers need the same source
    # charset as the library itself.
    target_compile_options(${TARGET_NAME} PUBLIC /utf-8)
    target_compile_options(${TARGET_NAME} PRIVATE /W4 /WX- /EHsc)

    # MathJax recurses deeply in QuickJS, so executables need a larger stack
    # than the 1 MB default. 32 MB works on x86 too, where 128 MB left too
    # little address space to create threads. GCC's default is large enough.
    target_link_options(${TARGET_NAME} INTERFACE "/STACK:33554432")
endif()
