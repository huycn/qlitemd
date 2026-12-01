#ifndef FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_SETTINGS_H_
#define FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_SETTINGS_H_

#include <memory>

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QtGlobal>

#include "markdown_types.h"
#include "theme_follower.h"

class QSettings;

// Rendering switches in the View menu, shared by every window.
struct ViewOptions {
  bool code_line_numbers = false;
  bool formulas = true;
  bool mermaid = true;
  // GitHub admonitions instead of the default MPE callouts.
  bool github_admonitions = false;
  // View > Fonts; empty fields keep the theme's fonts.
  MarkdownFonts fonts;

  bool operator==(const ViewOptions& other) const {
    return code_line_numbers == other.code_line_numbers &&
           formulas == other.formulas && mermaid == other.mermaid &&
           github_admonitions == other.github_admonitions &&
           fonts == other.fonts;
  }
  bool operator!=(const ViewOptions& other) const { return !(*this == other); }
};

// qtmdview reads a little smaller than the library's 15px default. Used while
// the user has not chosen a text size; headings, formulas and diagram
// labels follow it.
constexpr int kLiteViewerTextSizePx = 14;

// What MarkdownView gets for |fonts|: qtmdview's defaults filled in.
MarkdownFonts LiteViewerDocumentFonts(const MarkdownFonts& fonts);

// The document to reopen at the next start.
struct LastDocument {
  QString path;
  int scroll = 0;
};

// Typed access to qtmdview's QSettings. Every getter validates what it reads:
// a hand-edited or newer file falls back to the default instead of
// breaking the app.
class LiteViewerSettings {
 public:
  // The application's default QSettings (organization/application names).
  LiteViewerSettings();
  // An INI file at |ini_path|; used by tests.
  explicit LiteViewerSettings(const QString& ini_path);
  ~LiteViewerSettings();
  LiteViewerSettings(const LiteViewerSettings&) = delete;
  LiteViewerSettings& operator=(const LiteViewerSettings&) = delete;

  ThemeMode theme_mode() const;
  void set_theme_mode(ThemeMode mode);

  ViewOptions view_options() const;
  void set_view_options(const ViewOptions& options);

  // Zoom for new windows: the last one chosen in any window.
  qreal zoom() const;
  void set_zoom(qreal zoom);

  bool reopen_last_file() const;
  void set_reopen_last_file(bool enabled);
  LastDocument last_document() const;
  void set_last_document(const LastDocument& document);

  // QWidget::saveGeometry / QMainWindow::saveState of the window that last
  // moved, resized or changed its docks.
  QByteArray window_geometry() const;
  QByteArray window_state() const;
  void set_window_layout(const QByteArray& geometry, const QByteArray& state);

  QStringList recent_files() const;
  void set_recent_files(const QStringList& files);

  // Writes pending changes to disk.
  void Sync();

 private:
  std::unique_ptr<QSettings> settings_;
};

#endif  // FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_SETTINGS_H_
