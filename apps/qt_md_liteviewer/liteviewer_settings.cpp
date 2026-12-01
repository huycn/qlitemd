#include "liteviewer_settings.h"

#include <QSettings>
#include <QVariant>

#include "markdown_fonts.h"

namespace {

// "recent_files" and "theme_mode" predate this module; keep their names so
// existing settings files still load.
constexpr char kRecentFilesKey[] = "recent_files";
constexpr char kThemeModeKey[] = "theme_mode";
constexpr char kLineNumbersKey[] = "view/code_line_numbers";
constexpr char kFormulasKey[] = "view/formulas";
constexpr char kMermaidKey[] = "view/mermaid";
constexpr char kAdmonitionsKey[] = "view/admonitions";
constexpr char kZoomKey[] = "view/zoom";
constexpr char kTextFamilyKey[] = "fonts/text_family";
constexpr char kTextSizeKey[] = "fonts/text_size_px";
constexpr char kCodeFamilyKey[] = "fonts/code_family";
constexpr char kCodeSizeKey[] = "fonts/code_size_px";
constexpr char kReopenKey[] = "session/reopen_last_file";
constexpr char kLastFileKey[] = "session/last_file";
constexpr char kLastScrollKey[] = "session/last_scroll";
constexpr char kGeometryKey[] = "window/geometry";
constexpr char kStateKey[] = "window/state";

constexpr char kGithubAdmonitions[] = "github";
constexpr char kMpeAdmonitions[] = "mpe";

// MarkdownView's zoom range; anything outside is not a value we wrote.
constexpr qreal kMinZoom = 0.3;
constexpr qreal kMaxZoom = 5.0;

bool ReadBool(const QSettings& settings, const char* key, bool fallback) {
  const QVariant value = settings.value(QLatin1String(key));
  // INI files store booleans as "true"/"false" strings.
  if (!value.isValid()) {
    return fallback;
  }
  const QString text = value.toString().trimmed().toLower();
  if (text == QLatin1String("true") || text == QLatin1String("1")) {
    return true;
  }
  if (text == QLatin1String("false") || text == QLatin1String("0")) {
    return false;
  }
  return fallback;
}

// 0 (the theme default) for a missing or non-numeric value; the range check
// is NormalizeMarkdownFonts'.
int ReadSize(const QSettings& settings, const char* key) {
  bool ok = false;
  const int value = settings.value(QLatin1String(key)).toInt(&ok);
  return ok ? value : 0;
}

}  // namespace

MarkdownFonts LiteViewerDocumentFonts(const MarkdownFonts& fonts) {
  MarkdownFonts out = NormalizeMarkdownFonts(fonts);
  if (out.text_size_px == 0) {
    out.text_size_px = kLiteViewerTextSizePx;
  }
  return out;
}

LiteViewerSettings::LiteViewerSettings()
    : settings_(std::make_unique<QSettings>()) {}

LiteViewerSettings::LiteViewerSettings(const QString& ini_path)
    : settings_(std::make_unique<QSettings>(ini_path, QSettings::IniFormat)) {}

LiteViewerSettings::~LiteViewerSettings() = default;

ThemeMode LiteViewerSettings::theme_mode() const {
  ThemeMode mode = ThemeMode::kAuto;
  ParseThemeMode(settings_->value(QLatin1String(kThemeModeKey)).toString(),
                 &mode);
  return mode;
}

void LiteViewerSettings::set_theme_mode(ThemeMode mode) {
  settings_->setValue(QLatin1String(kThemeModeKey), ThemeModeName(mode));
}

ViewOptions LiteViewerSettings::view_options() const {
  const ViewOptions defaults;
  ViewOptions options;
  options.code_line_numbers =
      ReadBool(*settings_, kLineNumbersKey, defaults.code_line_numbers);
  options.formulas = ReadBool(*settings_, kFormulasKey, defaults.formulas);
  options.mermaid = ReadBool(*settings_, kMermaidKey, defaults.mermaid);
  options.github_admonitions =
      settings_->value(QLatin1String(kAdmonitionsKey)).toString() ==
      QLatin1String(kGithubAdmonitions);
  MarkdownFonts fonts;
  fonts.text_family =
      settings_->value(QLatin1String(kTextFamilyKey)).toString();
  fonts.text_size_px = ReadSize(*settings_, kTextSizeKey);
  fonts.code_family =
      settings_->value(QLatin1String(kCodeFamilyKey)).toString();
  fonts.code_size_px = ReadSize(*settings_, kCodeSizeKey);
  options.fonts = NormalizeMarkdownFonts(fonts);
  return options;
}

void LiteViewerSettings::set_view_options(const ViewOptions& options) {
  settings_->setValue(QLatin1String(kLineNumbersKey),
                      options.code_line_numbers);
  settings_->setValue(QLatin1String(kFormulasKey), options.formulas);
  settings_->setValue(QLatin1String(kMermaidKey), options.mermaid);
  settings_->setValue(
      QLatin1String(kAdmonitionsKey),
      QLatin1String(options.github_admonitions ? kGithubAdmonitions
                                               : kMpeAdmonitions));
  // Defaults are removed rather than written, so a later change of the
  // theme's fonts reaches users who never picked their own.
  const MarkdownFonts fonts = NormalizeMarkdownFonts(options.fonts);
  auto write = [this](const char* key, const QVariant& value, bool is_default) {
    if (is_default) {
      settings_->remove(QLatin1String(key));
    } else {
      settings_->setValue(QLatin1String(key), value);
    }
  };
  write(kTextFamilyKey, fonts.text_family, fonts.text_family.isEmpty());
  write(kTextSizeKey, fonts.text_size_px, fonts.text_size_px == 0);
  write(kCodeFamilyKey, fonts.code_family, fonts.code_family.isEmpty());
  write(kCodeSizeKey, fonts.code_size_px, fonts.code_size_px == 0);
}

qreal LiteViewerSettings::zoom() const {
  bool ok = false;
  const qreal zoom = settings_->value(QLatin1String(kZoomKey)).toDouble(&ok);
  if (!ok || zoom < kMinZoom || zoom > kMaxZoom) {
    return 1.0;
  }
  return zoom;
}

void LiteViewerSettings::set_zoom(qreal zoom) {
  settings_->setValue(QLatin1String(kZoomKey), zoom);
}

bool LiteViewerSettings::reopen_last_file() const {
  return ReadBool(*settings_, kReopenKey, true);
}

void LiteViewerSettings::set_reopen_last_file(bool enabled) {
  settings_->setValue(QLatin1String(kReopenKey), enabled);
}

LastDocument LiteViewerSettings::last_document() const {
  LastDocument document;
  document.path = settings_->value(QLatin1String(kLastFileKey)).toString();
  bool ok = false;
  const int scroll = settings_->value(QLatin1String(kLastScrollKey)).toInt(&ok);
  document.scroll = ok && scroll > 0 ? scroll : 0;
  return document;
}

void LiteViewerSettings::set_last_document(const LastDocument& document) {
  settings_->setValue(QLatin1String(kLastFileKey), document.path);
  settings_->setValue(QLatin1String(kLastScrollKey), document.scroll);
}

QByteArray LiteViewerSettings::window_geometry() const {
  return settings_->value(QLatin1String(kGeometryKey)).toByteArray();
}

QByteArray LiteViewerSettings::window_state() const {
  return settings_->value(QLatin1String(kStateKey)).toByteArray();
}

void LiteViewerSettings::set_window_layout(const QByteArray& geometry,
                                           const QByteArray& state) {
  settings_->setValue(QLatin1String(kGeometryKey), geometry);
  settings_->setValue(QLatin1String(kStateKey), state);
}

QStringList LiteViewerSettings::recent_files() const {
  return settings_->value(QLatin1String(kRecentFilesKey)).toStringList();
}

void LiteViewerSettings::set_recent_files(const QStringList& files) {
  settings_->setValue(QLatin1String(kRecentFilesKey), files);
}

void LiteViewerSettings::Sync() { settings_->sync(); }
