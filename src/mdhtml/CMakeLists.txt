set(MDHTML_TARGET qlitemd_mdhtml)

# QuickJS is always part of the build: highlight.js, mermaid.js and the
# MathJax formula builds all use it. Payloads are qjsc bytecode, generated per
# build directory because it is tied to the QuickJS version and word size.
set(MDHTML_QUICKJS_SOURCES "")
if(NOT TARGET qjsc)
    message(FATAL_ERROR
        "qlitemd_mdhtml needs qjsc: add quickjs-ng before src/mdhtml")
endif()
set(MDHTML_BYTECODE_DIR "${CMAKE_CURRENT_BINARY_DIR}/bytecode")
set(MDHTML_BYTECODE_SRCS "")
foreach(entry "md_hl:highlight.min.js"
              "md_mj:mathjax-svg.min.js"
              "md_mm:mermaid.js"
              "md_ds:dom_shim.js"
              "md_pb:path_bbox.js")
    string(REPLACE ":" ";" parts "${entry}")
    list(GET parts 0 symbol)
    list(GET parts 1 filename)
    set(js_file "${PROJECT_SOURCE_DIR}/resources/${filename}")
    set(c_file "${MDHTML_BYTECODE_DIR}/${symbol}.c")
    add_custom_command(
        OUTPUT "${c_file}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${MDHTML_BYTECODE_DIR}"
        COMMAND "$<TARGET_FILE:qjsc>" -C -s -s -N ${symbol}
                -o "${c_file}" "${js_file}"
        DEPENDS "${js_file}" qjsc
        COMMENT "qjsc(mdhtml): ${filename} -> ${symbol}.c"
        VERBATIM
    )
    list(APPEND MDHTML_BYTECODE_SRCS "${c_file}")
endforeach()
list(APPEND MDHTML_QUICKJS_SOURCES
    md_bytecode.h
    md_js_runtime.cpp
    md_js_runtime.h
    ${MDHTML_BYTECODE_SRCS})

add_library(${MDHTML_TARGET} STATIC
    md_assembler.cpp
    md_assembler.h
    md_block_model.cpp
    md_block_model.h
    md_callout.cpp
    md_callout.h
    md_font_metrics.cpp
    md_font_metrics.h
    md_formula.cpp
    md_formula.h
    md_hash.cpp
    md_hash.h
    md_highlight.cpp
    md_highlight.h
    md_mermaid.cpp
    md_mermaid.h
    md_parser.cpp
    md_parser.h
    md_pipeline.cpp
    md_pipeline.h
    md_svg.cpp
    md_svg.h
    md_task_list.cpp
    md_task_list.h
    md_text.cpp
    md_text.h
    md_types.h
    ${MDHTML_QUICKJS_SOURCES}
)

target_include_directories(${MDHTML_TARGET}
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
)
find_package(Threads REQUIRED)
target_link_libraries(${MDHTML_TARGET}
    PRIVATE
    md4c
    Threads::Threads
)

# Formula compiles both backends: RaTeX when the platform provides the
# prebuilt library, plus MathJax in QuickJS everywhere.
if(TARGET qlitemd::ratex)
    target_link_libraries(${MDHTML_TARGET} PRIVATE qlitemd::ratex)
    target_compile_definitions(${MDHTML_TARGET} PUBLIC
        QLITEMD_MDHTML_FORMULA_RATEX=1)
endif()
if(TARGET qlitemd::merman)
    target_link_libraries(${MDHTML_TARGET} PRIVATE qlitemd::merman)
    target_compile_definitions(${MDHTML_TARGET} PUBLIC
        QLITEMD_MDHTML_MERMAID_MERMAN=1)
endif()
target_link_libraries(${MDHTML_TARGET} PRIVATE qjs)
target_compile_definitions(${MDHTML_TARGET} PUBLIC
    QLITEMD_MDHTML_QUICKJS=1)
if(TARGET qlitemd_runtime_dlls)
    add_dependencies(${MDHTML_TARGET} qlitemd_runtime_dlls)
endif()
target_compile_features(${MDHTML_TARGET} PUBLIC cxx_std_17)
set_target_properties(${MDHTML_TARGET} PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)

if(MSVC)
    target_compile_options(${MDHTML_TARGET} PRIVATE /utf-8 /W4 /WX- /EHsc)
endif()

add_library(qlitemd::mdhtml ALIAS ${MDHTML_TARGET})
