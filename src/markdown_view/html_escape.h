#ifndef FILE_MARKDOWN_HTML_ESCAPE_H_
#define FILE_MARKDOWN_HTML_ESCAPE_H_

#include <QString>

// Escapes HTML text and double-quoted attribute values. The set (& < > ")
// matches md4c-html, so both outputs can be joined.
QString EscapeHtml(const QString& text);

// Reverses EscapeHtml, plus the apostrophe entities that raw HTML or
// highlight.js may contain (&#x27; &#39; &apos;).
QString UnescapeHtml(const QString& text);

#endif  // FILE_MARKDOWN_HTML_ESCAPE_H_
