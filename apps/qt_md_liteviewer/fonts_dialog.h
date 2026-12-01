#ifndef FILE_APPS_QT_MD_LITEVIEWER_FONTS_DIALOG_H_
#define FILE_APPS_QT_MD_LITEVIEWER_FONTS_DIALOG_H_

#include <QDialog>

#include "markdown_types.h"

class QDialogButtonBox;
class QFontComboBox;
class QSpinBox;

// View > Fonts: text and code family and size. Every edit is reported at
// once through fontsChanged() so the documents preview it; the caller
// restores the original fonts when the dialog is rejected.
//
// A field the user has not touched stays at the default (empty family or
// size 0), even though the widgets show what that default resolves to.
class FontsDialog : public QDialog {
  Q_OBJECT

 public:
  // |defaults| is what the host shows for an unset field; its own unset
  // fields mean the theme's.
  FontsDialog(const MarkdownFonts& fonts, const MarkdownFonts& defaults,
              QWidget* parent = nullptr);

  const MarkdownFonts& fonts() const { return fonts_; }

  QFontComboBox* text_family_box() const { return text_family_; }
  QSpinBox* text_size_box() const { return text_size_; }
  QFontComboBox* code_family_box() const { return code_family_; }
  QSpinBox* code_size_box() const { return code_size_; }

  // Restore Defaults: every field back to the theme's.
  void ResetToDefaults();

 signals:
  void fontsChanged(const MarkdownFonts& fonts);

 private:
  void initUi();
  void initSignals();
  // Shows |fonts_| in the widgets without reporting it as an edit.
  void ShowFonts();

  MarkdownFonts fonts_;
  MarkdownFonts defaults_;
  QFontComboBox* text_family_ = nullptr;
  QSpinBox* text_size_ = nullptr;
  QFontComboBox* code_family_ = nullptr;
  QSpinBox* code_size_ = nullptr;
  QDialogButtonBox* buttons_ = nullptr;
};

#endif  // FILE_APPS_QT_MD_LITEVIEWER_FONTS_DIALOG_H_
