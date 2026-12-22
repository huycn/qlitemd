#ifndef FILE_RATEX_FFI_H_
#define FILE_RATEX_FFI_H_

#include <stddef.h>

// C ABI of RaTeX. Upstream (0.1.16) only offers display list JSON; SVG export
// comes from a local patch (see patches/ratex/0001-add-svg-ffi.patch). The
// structs must match the Rust side field by field. Add new fields at the end
// only; struct_size tells which ones the caller knows.
#ifdef __cplusplus
extern "C" {
#endif

typedef struct RatexColor {
  float r;
  float g;
  float b;
  float a;
} RatexColor;

typedef struct RatexOptions {
  // Must be sizeof(RatexOptions); if smaller, only the covered fields are read.
  size_t struct_size;
  // 0 = inline (text style), 1 = display (display style)
  int display_mode;
  // NULL = black
  const RatexColor* color;
  // Added by the local patch; defaults apply when struct_size excludes them.
  double font_size;     // User units per em, default 40
  double padding;       // Space on all sides, default 4
  double stroke_width;  // Line width of unfilled paths, default 1.5
} RatexOptions;

typedef struct RatexResult {
  // NUL-terminated UTF-8 SVG on success; free with ratex_free_display_list.
  char* data;
  // 0 = success
  int error_code;
} RatexResult;

// Parses TeX and renders a standalone SVG (glyphs as <path>, colour in fill).
// On failure error_code != 0; ratex_get_last_error has the text (thread-local).
RatexResult ratex_render_svg(const char* latex, const RatexOptions* opts);

// Frees a string returned by ratex_render_svg or ratex_parse_and_layout.
void ratex_free_display_list(char* ptr);

// Reason of the last failure; thread-local, valid until the next call.
const char* ratex_get_last_error(void);

#ifdef __cplusplus
}
#endif

#endif  // FILE_RATEX_FFI_H_
