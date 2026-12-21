# Headless tests for the Qt widget.
include_directories(${PROJECT_SOURCE_DIR}/tests/support)

# Image tokens and disk cache entries are looked up by these keys.
add_unit_test(
    NAME test_render_keys
    SOURCES render_keys_test.cpp
    LIBS qlitemd::markdown_view
    QT_MODULES Core Gui
    LABELS MARKDOWN
)

add_unit_test(
    NAME test_svg_rasterizer
    SOURCES svg_rasterizer_test.cpp
    LIBS qlitemd::markdown_view
    QT_MODULES Gui
    LABELS MARKDOWN
    NO_GTEST_MAIN
)

# Mermaid's two post-processing steps map strings to strings, so each detail can
# be asserted in milliseconds.
add_unit_test(
    NAME test_mermaid_svg_cleanup
    SOURCES mermaid_svg_cleanup_test.cpp
    LIBS qlitemd::markdown_view
    QT_MODULES Core
    LABELS MARKDOWN
)

add_unit_test(
    NAME test_markdown_render_context
    SOURCES render_context_test.cpp
    LIBS qlitemd::markdown_view
    QT_MODULES Core
    LABELS MARKDOWN
)

# Switches: no engine is loaded with formulas and Mermaid off, and line numbers
# change the structure. Needs Widgets and its own QApplication, hence
# NO_GTEST_MAIN.
add_unit_test(
    NAME test_render_diagnostics
    SOURCES render_diagnostics_test.cpp
    LIBS qlitemd::markdown_view
    QT_MODULES Core
    LABELS MARKDOWN
)

# Theme to stylesheet and formula colour: the qrc alias and the path in the code
# live in two places, and this test ties them together.
add_unit_test(
    NAME test_markdown_theme
    SOURCES theme_test.cpp
    LIBS qlitemd::markdown_view
    QT_MODULES Core
    LABELS MARKDOWN
)

# MD_MARKDOWN_CSS override: the CSS wins, a theme only changes formulas and
# Mermaid, and any theme but Light warns. Needs its own process because the
# variable is read only by the first LoadDefaultCss.
add_unit_test(
    NAME test_css_override
    SOURCES css_override_test.cpp
    LIBS qlitemd::markdown_view
    QT_MODULES Widgets Test
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
# Renders formulas through MarkdownView; the first font scan can take more than
# ten seconds on Linux.
set_tests_properties(test_css_override PROPERTIES TIMEOUT 120)

# Persistent cache: keys, hits, damaged entries, disabling, eviction and
# clearing, all in temporary directories.
add_unit_test(
    NAME test_render_cache
    SOURCES render_cache_test.cpp
    LIBS qlitemd::markdown_view
    QT_MODULES Core
    LABELS MARKDOWN
)

# Layout debouncing: no layout for a height-only resize, the guard, merged zoom
# steps. Judged by the number of layouts.
add_unit_test(
    NAME test_layout_debounce
    SOURCES layout_debounce_test.cpp
    LIBS qlitemd::markdown_view
    QT_MODULES Widgets Test
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_layout_debounce PROPERTIES TIMEOUT 120)

# qlitehtml images and selection: MarkdownView's image menu and emptying the
# find box rely on imageAt() and clearSelection(). Tested on the widget itself,
# since synthetic clicks cannot cover them.
add_unit_test(
    NAME test_qlitehtml_image
    SOURCES qlitehtml_image_test.cpp
    LIBS qlitehtml
    INCLUDES ${PROJECT_SOURCE_DIR}/3rdparty/qlitehtml/src
    QT_MODULES Widgets Test
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_qlitehtml_image PROPERTIES TIMEOUT 30)

add_unit_test(
    NAME test_qlitehtml_selection
    SOURCES qlitehtml_selection_test.cpp
    LIBS qlitehtml
    INCLUDES ${PROJECT_SOURCE_DIR}/3rdparty/qlitehtml/src
    QT_MODULES Widgets Test
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_qlitehtml_selection PROPERTIES TIMEOUT 30)

add_unit_test(
    NAME test_render_toggles
    SOURCES render_toggles_test.cpp
    LIBS qlitemd::markdown_view
    QT_MODULES Widgets Test
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_render_toggles PROPERTIES TIMEOUT 120)

add_unit_test(
    NAME test_markdown_blocks
    SOURCES markdown_blocks_test.cpp
    LIBS qlitemd::markdown_view
    QT_MODULES Widgets Test
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_markdown_blocks PROPERTIES TIMEOUT 120)

add_unit_test(
    NAME test_markdown_view
    SOURCES markdown_view_test.cpp
    LIBS qlitemd::markdown_view
    QT_MODULES Core
    LABELS MARKDOWN
)

# Finding and printing: abilities of the widget that this module passes through,
# so only the smallest behavior is checked: a match is found or not, and a PDF
# really comes out. Headless (offscreen, QPrinter(PdfFormat) to a temporary
# file). Needs Widgets, PrintSupport and its own QApplication, hence
# NO_GTEST_MAIN.
add_unit_test(
    NAME test_markdown_view_actions
    SOURCES markdown_view_actions_test.cpp
    LIBS qlitemd::markdown_view
    QT_MODULES Widgets PrintSupport Test
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_markdown_view_actions PROPERTIES TIMEOUT 120)
# markdown_fonts.h maps settings onto the core's MdBodyFont.
target_include_directories(test_markdown_view_actions PRIVATE
    ${PROJECT_SOURCE_DIR}/src/mdhtml)
