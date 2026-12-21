#include "html_escape.h"

QString EscapeHtml(const QString& text) {
  QString out = text;
  out.replace(QChar('&'), QStringLiteral("&amp;"));
  out.replace(QChar('<'), QStringLiteral("&lt;"));
  out.replace(QChar('>'), QStringLiteral("&gt;"));
  out.replace(QChar('"'), QStringLiteral("&quot;"));
  return out;
}

QString UnescapeHtml(const QString& text) {
  QString out = text;
  out.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
  out.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
  out.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
  out.replace(QStringLiteral("&#x27;"), QStringLiteral("'"));
  out.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
  out.replace(QStringLiteral("&apos;"), QStringLiteral("'"));
  // "&amp;" comes last: earlier, it would turn "&amp;lt;" into "&lt;", which
  // the rules above would then decode a second time.
  out.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
  return out;
}
