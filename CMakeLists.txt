cmake_minimum_required(VERSION 3.19)

project(qlitemd VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# The core is linked into both executables and tests; keep static targets PIC
# so they stay usable from a shared object on ELF. MSVC ignores this.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Native .so files sit next to the executables (see qlitemd_runtime_dlls);
# $ORIGIN lets the Linux loader find them there.
if(NOT WIN32)
    set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
    set(CMAKE_BUILD_RPATH "$ORIGIN")
endif()

if(MSVC)
    # Keep the runtime consistent with Qt's /MD binaries and make the
    # standard CRT import libraries available to third-party C targets.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
    add_compile_definitions(NOMINMAX)
    add_compile_options(/utf-8)
endif()

# Third-party projects do not ship install rules in this repository. CMake
# still emits include() lines for their build directories, so leave a small
# placeholder instead of failing during `cmake --install`.
function(qlitemd_skip_subdir_install build_subdir)
    set(_install_script
        "${PROJECT_BINARY_DIR}/${build_subdir}/cmake_install.cmake")
    if(NOT EXISTS "${_install_script}")
        file(WRITE "${_install_script}"
            "# qlitemd: third-party install rules are disabled\n")
    endif()
endfunction()

option(QLITEMD_BUILD_TESTS "Build the tests" ON)
option(QLITEMD_INSTALL "Generate install rules" ON)

set(QLITEMD_SVG_BACKEND "resvg" CACHE STRING "SVG rasterizer: resvg or qtsvg")
set_property(CACHE QLITEMD_SVG_BACKEND PROPERTY STRINGS resvg qtsvg)
if(NOT QLITEMD_SVG_BACKEND MATCHES "^(resvg|qtsvg)$")
    message(FATAL_ERROR "QLITEMD_SVG_BACKEND must be resvg or qtsvg")
endif()

# Native libraries are filed by platform: win-x64, win-x86, linux-x64,
# linux-arm64.
string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" _qlitemd_processor)
if(_qlitemd_processor MATCHES "^(aarch64|arm64)$")
    set(QLITEMD_ARCH arm64)
elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(QLITEMD_ARCH x64)
else()
    set(QLITEMD_ARCH x86)
endif()
if(WIN32)
    set(QLITEMD_PLATFORM_DIR "win-${QLITEMD_ARCH}")
else()
    set(QLITEMD_PLATFORM_DIR "linux-${QLITEMD_ARCH}")
endif()

set(_qlitemd_resvg_dir "${PROJECT_SOURCE_DIR}/3rdparty/resvg")
set(_qlitemd_merman_dir "${PROJECT_SOURCE_DIR}/3rdparty/merman")
set(_qlitemd_ratex_dir "${PROJECT_SOURCE_DIR}/3rdparty/ratex")

# Native library file name: <name>.dll on Windows, lib<name>.so on Linux.
function(qlitemd_native_lib_name out_var lib_name)
    if(WIN32)
        set(${out_var} "${lib_name}.dll" PARENT_SCOPE)
    else()
        set(${out_var} "lib${lib_name}.so" PARENT_SCOPE)
    endif()
endfunction()
function(qlitemd_native_available out_var dir lib_name)
    qlitemd_native_lib_name(_file_name "${lib_name}")
    if(EXISTS "${dir}/bin/${QLITEMD_PLATFORM_DIR}/${_file_name}")
        set(${out_var} TRUE PARENT_SCOPE)
    else()
        set(${out_var} FALSE PARENT_SCOPE)
    endif()
endfunction()

qlitemd_native_available(_qlitemd_has_resvg "${_qlitemd_resvg_dir}" resvg)
qlitemd_native_available(_qlitemd_has_merman "${_qlitemd_merman_dir}" merman_ffi)
qlitemd_native_available(_qlitemd_has_ratex "${_qlitemd_ratex_dir}" ratex_ffi)

# Fall back to qtsvg when the platform has no resvg binary, so configuring
# always works.
if(QLITEMD_SVG_BACKEND STREQUAL "resvg" AND NOT _qlitemd_has_resvg)
    message(STATUS
        "resvg binary missing for ${QLITEMD_PLATFORM_DIR}; using qtsvg")
    set(QLITEMD_SVG_BACKEND qtsvg)
endif()

# Formula and Mermaid each compile every backend the platform can provide:
# RaTeX/merman when their prebuilt libraries exist, plus QuickJS/MathJax and
# mermaid.js. The renderer picks one per render at runtime.
#
# QuickJS is unconditionally part of the build.

# Log the backends, so CI and local builds do not have to read them from the
# cache.
set(_qlitemd_formula_backends "quickjs")
if(_qlitemd_has_ratex)
    set(_qlitemd_formula_backends "ratex+quickjs")
endif()
set(_qlitemd_mermaid_backends "quickjs")
if(_qlitemd_has_merman)
    set(_qlitemd_mermaid_backends "merman+quickjs")
endif()
message(STATUS
    "qlitemd backends: SVG=${QLITEMD_SVG_BACKEND}, "
    "Formula=${_qlitemd_formula_backends} (runtime switch), "
    "Mermaid=${_qlitemd_mermaid_backends} (runtime switch), "
    "arch=${QLITEMD_ARCH}")

# Prebuilt native backends. Keep them as imported targets so the rest of the
# build never needs Rust; upgrade instructions live in their VERSION.md files.
# Every library the platform has is imported and staged; which one is used is
# decided at run time.
set(_qlitemd_runtime_libs "")
if(QLITEMD_SVG_BACKEND STREQUAL "resvg")
    qlitemd_native_lib_name(_resvg_file resvg)
    add_library(qlitemd_resvg SHARED IMPORTED)
    set_target_properties(qlitemd_resvg PROPERTIES
        IMPORTED_LOCATION
            "${_qlitemd_resvg_dir}/bin/${QLITEMD_PLATFORM_DIR}/${_resvg_file}"
        INTERFACE_INCLUDE_DIRECTORIES "${_qlitemd_resvg_dir}/include")
    if(WIN32)
        set_target_properties(qlitemd_resvg PROPERTIES
            IMPORTED_IMPLIB
                "${_qlitemd_resvg_dir}/bin/${QLITEMD_PLATFORM_DIR}/resvg.dll.lib")
    endif()
    add_library(qlitemd::resvg ALIAS qlitemd_resvg)
    list(APPEND _qlitemd_runtime_libs
        "${_qlitemd_resvg_dir}/bin/${QLITEMD_PLATFORM_DIR}/${_resvg_file}")
endif()

if(_qlitemd_has_merman)
    qlitemd_native_lib_name(_merman_file merman_ffi)
    add_library(qlitemd_merman SHARED IMPORTED)
    set_target_properties(qlitemd_merman PROPERTIES
        IMPORTED_LOCATION
            "${_qlitemd_merman_dir}/bin/${QLITEMD_PLATFORM_DIR}/${_merman_file}"
        INTERFACE_INCLUDE_DIRECTORIES "${_qlitemd_merman_dir}/include")
    if(WIN32)
        set_target_properties(qlitemd_merman PROPERTIES
            IMPORTED_IMPLIB
                "${_qlitemd_merman_dir}/bin/${QLITEMD_PLATFORM_DIR}/merman_ffi.dll.lib")
    endif()
    add_library(qlitemd::merman ALIAS qlitemd_merman)
    list(APPEND _qlitemd_runtime_libs
        "${_qlitemd_merman_dir}/bin/${QLITEMD_PLATFORM_DIR}/${_merman_file}")
endif()

if(_qlitemd_has_ratex)
    qlitemd_native_lib_name(_ratex_file ratex_ffi)
    add_library(qlitemd_ratex SHARED IMPORTED)
    set_target_properties(qlitemd_ratex PROPERTIES
        IMPORTED_LOCATION
            "${_qlitemd_ratex_dir}/bin/${QLITEMD_PLATFORM_DIR}/${_ratex_file}"
        INTERFACE_INCLUDE_DIRECTORIES "${_qlitemd_ratex_dir}/include")
    if(WIN32)
        set_target_properties(qlitemd_ratex PROPERTIES
            IMPORTED_IMPLIB
                "${_qlitemd_ratex_dir}/bin/${QLITEMD_PLATFORM_DIR}/ratex_ffi.dll.lib")
    endif()
    add_library(qlitemd::ratex ALIAS qlitemd_ratex)
    list(APPEND _qlitemd_runtime_libs
        "${_qlitemd_ratex_dir}/bin/${QLITEMD_PLATFORM_DIR}/${_ratex_file}")
endif()

# The prebuilt .so files carry no SONAME, so a plain link would record their
# absolute source-tree path in every binary (DT_NEEDED), and installed or
# copied binaries would break. NO_SONAME links them as -l<name>, so the
# loader finds them through RPATH ($ORIGIN in the build tree; see each
# target's INSTALL_RPATH once installed).
if(NOT WIN32)
    foreach(_qlitemd_native_target qlitemd_resvg qlitemd_merman qlitemd_ratex)
        if(TARGET ${_qlitemd_native_target})
            set_target_properties(${_qlitemd_native_target} PROPERTIES
                IMPORTED_NO_SONAME TRUE)
        endif()
    endforeach()
endif()

# Tests and the application use different runtime directories; stage the
# native libraries next to each so ctest and qtmdview start without a
# manually adjusted PATH/LD_LIBRARY_PATH.
if(_qlitemd_runtime_libs)
    add_custom_target(qlitemd_runtime_dlls ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory "${PROJECT_BINARY_DIR}/bin"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${PROJECT_BINARY_DIR}/bin/tests"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${_qlitemd_runtime_libs} "${PROJECT_BINARY_DIR}/bin"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${_qlitemd_runtime_libs} "${PROJECT_BINARY_DIR}/bin/tests"
        COMMENT "Stage native backend libraries"
        VERBATIM)
endif()

# ----------------------------------------------------------------- Qt
if(NOT DEFINED QLITEMD_QT_MAJOR)
    # Release kit is Qt 6; fall back to Qt 5 only when no Qt 6 is visible, so
    # a Qt 5 prefix still configures without the option.
    find_package(Qt6 QUIET COMPONENTS Core)
    if(Qt6_FOUND)
        set(_qlitemd_qt_default 6)
    else()
        set(_qlitemd_qt_default 5)
    endif()
    set(QLITEMD_QT_MAJOR ${_qlitemd_qt_default} CACHE STRING
        "Qt major version (5 or 6)")
endif()
set(QT_VERSION_MAJOR ${QLITEMD_QT_MAJOR})
# Network: QLocalServer/QLocalSocket for the single-instance hand-off.
set(_qlitemd_qt_components Core Gui Widgets Svg PrintSupport Network)
if(QLITEMD_BUILD_TESTS)
    list(APPEND _qlitemd_qt_components Test)
endif()
# Linux: read the dark/light preference from xdg-desktop-portal.
if(UNIX AND NOT APPLE)
    set(QLITEMD_LITEVIEWER_PORTAL ON)
    list(APPEND _qlitemd_qt_components DBus)
else()
    set(QLITEMD_LITEVIEWER_PORTAL OFF)
endif()
if(QLITEMD_QT_MAJOR EQUAL 6)
    find_package(Qt6 REQUIRED COMPONENTS ${_qlitemd_qt_components})
else()
    find_package(Qt5 5.12 REQUIRED COMPONENTS ${_qlitemd_qt_components})
endif()

# ------------------------------------------------------------ litehtml
set(CMAKE_SKIP_INSTALL_RULES TRUE)
add_subdirectory(3rdparty/litehtml "${PROJECT_BINARY_DIR}/litehtml")
unset(CMAKE_SKIP_INSTALL_RULES)
qlitemd_skip_subdir_install(litehtml)
target_include_directories(litehtml SYSTEM INTERFACE
    "${PROJECT_SOURCE_DIR}/3rdparty/litehtml/include"
    "${PROJECT_SOURCE_DIR}/3rdparty/litehtml/src")

# ----------------------------------------------------------- qlitehtml
set(QLITEHTML_LIBRARY_TYPE STATIC)
set(CMAKE_SKIP_INSTALL_RULES TRUE)
add_subdirectory(3rdparty/qlitehtml/src
                 "${PROJECT_BINARY_DIR}/qlitehtml")
unset(CMAKE_SKIP_INSTALL_RULES)
qlitemd_skip_subdir_install(qlitehtml)
set_target_properties(qlitehtml PROPERTIES AUTOMOC ON)

# --------------------------------------------------------------- md4c
add_library(md4c STATIC
    "${PROJECT_SOURCE_DIR}/3rdparty/md4c/src/md4c.c"
    "${PROJECT_SOURCE_DIR}/3rdparty/md4c/src/md4c-html.c"
    "${PROJECT_SOURCE_DIR}/3rdparty/md4c/src/entity.c")
target_include_directories(md4c PUBLIC
    "${PROJECT_SOURCE_DIR}/3rdparty/md4c/src")
set_target_properties(md4c PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# ------------------------------------------------------------- QuickJS
# Always built: highlight.js, the mermaid.js fallback and MathJax need it.
set(QJS_ENABLE_INSTALL OFF CACHE BOOL "Do not install QuickJS" FORCE)
add_subdirectory(3rdparty/quickjs-ng)
qlitemd_skip_subdir_install(3rdparty/quickjs-ng)

# ---------------------------------------------------- Qt-free mdhtml core
# Needs the QuickJS/qjsc targets above, so it comes after the vendored
# dependencies.
add_subdirectory(src/mdhtml)

# ------------------------------------------------------------ modules
add_subdirectory(src/markdown_view)

# ------------------------------------------------------------- install
# Runtime (with the application's own rules) and Licenses; the libraries are
# linked statically and not installed.
if(QLITEMD_INSTALL)
    install(FILES LICENSE NOTICE README.md
        DESTINATION .
        COMPONENT Licenses)
    install(FILES 3rdparty/litehtml/LICENSE
        DESTINATION licenses/litehtml COMPONENT Licenses)
    install(FILES 3rdparty/litehtml/src/gumbo/LICENSE
        DESTINATION licenses/gumbo COMPONENT Licenses)
    install(FILES 3rdparty/md4c/LICENSE.md
        DESTINATION licenses/md4c COMPONENT Licenses)
    install(FILES 3rdparty/quickjs-ng/LICENSE
        DESTINATION licenses/quickjs COMPONENT Licenses)
    install(DIRECTORY 3rdparty/qlitehtml/LICENSES
        DESTINATION licenses/qlitehtml COMPONENT Licenses)
    install(FILES 3rdparty/resvg/LICENSE-APACHE 3rdparty/resvg/LICENSE-MIT
        3rdparty/resvg/VERSION.md
        DESTINATION licenses/resvg COMPONENT Licenses)
    install(FILES 3rdparty/merman/LICENSE-APACHE 3rdparty/merman/LICENSE-MIT
        3rdparty/merman/THIRD_PARTY_NOTICES.md 3rdparty/merman/VERSION.md
        DESTINATION licenses/merman COMPONENT Licenses)
    install(FILES 3rdparty/ratex/LICENSE 3rdparty/ratex/VERSION.md
        DESTINATION licenses/ratex COMPONENT Licenses)
    # Native backends: DLLs next to the executable on Windows, lib/ on Linux,
    # where the executable's RUNPATH ($ORIGIN/../lib) finds them.
    if(_qlitemd_runtime_libs)
        if(WIN32)
            install(FILES ${_qlitemd_runtime_libs}
                DESTINATION bin COMPONENT Runtime)
        else()
            install(FILES ${_qlitemd_runtime_libs}
                DESTINATION lib COMPONENT Runtime)
        endif()
    endif()
    install(FILES resources/licenses/highlightjs/LICENSE
        DESTINATION licenses/highlightjs COMPONENT Licenses)
    install(FILES resources/licenses/mathjax/LICENSE
        DESTINATION licenses/mathjax COMPONENT Licenses)
    install(FILES resources/licenses/mermaid/LICENSE
        DESTINATION licenses/mermaid COMPONENT Licenses)
    install(FILES resources/licenses/mermaidx/LICENSE
        DESTINATION licenses/mermaidx COMPONENT Licenses)
endif()

# --------------------------------------------------------------- tests
if(QLITEMD_BUILD_TESTS)
    enable_testing()
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    add_subdirectory(3rdparty/googletest)
    qlitemd_skip_subdir_install(3rdparty/googletest)
    include(cmake/test_helpers.cmake)
    add_subdirectory(tests/mdhtml)
    add_subdirectory(tests/markdown_view)
    add_subdirectory(tests/qt_md_liteviewer)
endif()

# --------------------------------------------------------- application
add_subdirectory(apps/qt_md_liteviewer)
