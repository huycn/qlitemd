#include "fonts_dialog.h"

#include <QDialogButtonBox>
#include <QFont>
#include <QFontComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

#include "markdown_fonts.h"

namespace {

QSpinBox* MakeSizeBox(QWidget* parent, const QString& object_name) {
  auto* box = new QSpinBox(parent);
  box->setObjectName(object_name);
  box->setRange(kMarkdownMinFontSizePx, kMarkdownMaxFontSizePx);
  //: Unit after a font size in pixels.
  box->setSuffix(FontsDialog::tr(" px"));
  return box;
}

}  // namespace

FontsDialog::FontsDialog(const MarkdownFonts& fonts,
                         const MarkdownFonts& defaults, QWidget* parent)
    : QDialog(parent),
      fonts_(NormalizeMarkdownFonts(fonts)),
      defaults_(NormalizeMarkdownFonts(defaults)) {
  initUi();
  initSignals();
  ShowFonts();
}

void FontsDialog::initUi() {
  setObjectName(QStringLiteral("liteviewer_fonts_dialog"));
  setWindowTitle(tr("Fonts"));

  text_family_ = new QFontComboBox(this);
  text_family_->setObjectName(QStringLiteral("liteviewer_text_family_box"));
  text_size_ = MakeSizeBox(this, QStringLiteral("liteviewer_text_size_box"));
  code_family_ = new QFontComboBox(this);
  code_family_->setObjectName(QStringLiteral("liteviewer_code_family_box"));
  code_family_->setFontFilters(QFontComboBox::MonospacedFonts);
  code_size_ = MakeSizeBox(this, QStringLiteral("liteviewer_code_size_box"));

  auto row = [this](QFontComboBox* family, QSpinBox* size) {
    auto* layout = new QHBoxLayout();
    layout->addWidget(family, 1);
    layout->addWidget(size);
    return layout;
  };
  auto* form = new QFormLayout();
  // addRow(QString, QLayout*) gives the label no buddy, and a label without
  // one prints the '&' instead of making it a mnemonic.
  auto label = [this](const QString& text, const QString& object_name,
                      QWidget* buddy) {
    auto* widget = new QLabel(text, this);
    widget->setObjectName(object_name);
    widget->setBuddy(buddy);
    return widget;
  };
  form->addRow(label(tr("&Text:"), QStringLiteral("liteviewer_text_font_label"),
                     text_family_),
               row(text_family_, text_size_));
  form->addRow(label(tr("&Code:"), QStringLiteral("liteviewer_code_font_label"),
                     code_family_),
               row(code_family_, code_size_));

  buttons_ =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel |
                               QDialogButtonBox::RestoreDefaults,
                           this);
  buttons_->setObjectName(QStringLiteral("liteviewer_fonts_buttons"));

  auto* layout = new QVBoxLayout(this);
  layout->addLayout(form);
  layout->addWidget(buttons_);
}

void FontsDialog::initSignals() {
  connect(text_family_, &QFontComboBox::currentFontChanged, this,
          [this](const QFont& font) {
            fonts_.text_family = font.family();
            emit fontsChanged(fonts_);
          });
  connect(code_family_, &QFontComboBox::currentFontChanged, this,
          [this](const QFont& font) {
            fonts_.code_family = font.family();
            emit fontsChanged(fonts_);
          });
  connect(text_size_, QOverload<int>::of(&QSpinBox::valueChanged), this,
          [this](int value) {
            fonts_.text_size_px = value;
            emit fontsChanged(fonts_);
          });
  connect(code_size_, QOverload<int>::of(&QSpinBox::valueChanged), this,
          [this](int value) {
            fonts_.code_size_px = value;
            emit fontsChanged(fonts_);
          });
  connect(buttons_, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons_, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(buttons_->button(QDialogButtonBox::RestoreDefaults),
          &QPushButton::clicked, this, &FontsDialog::ResetToDefaults);
}

void FontsDialog::ResetToDefaults() {
  if (fonts_ == MarkdownFonts()) {
    return;
  }
  fonts_ = MarkdownFonts();
  ShowFonts();
  emit fontsChanged(fonts_);
}

void FontsDialog::ShowFonts() {
  const QSignalBlocker block_text_family(text_family_);
  const QSignalBlocker block_text_size(text_size_);
  const QSignalBlocker block_code_family(code_family_);
  const QSignalBlocker block_code_size(code_size_);
  auto pick = [](const QString& chosen, const QString& host,
                 const QString& theme) {
    return !chosen.isEmpty() ? chosen : !host.isEmpty() ? host : theme;
  };
  auto size = [](int chosen, int host, int theme) {
    return chosen > 0 ? chosen : host > 0 ? host : theme;
  };
  text_family_->setCurrentFont(QFont(pick(
      fonts_.text_family, defaults_.text_family, ResolvedDefaultTextFamily())));
  code_family_->setCurrentFont(QFont(pick(
      fonts_.code_family, defaults_.code_family, ResolvedDefaultCodeFamily())));
  text_size_->setValue(size(fonts_.text_size_px, defaults_.text_size_px,
                            kMarkdownDefaultTextSizePx));
  code_size_->setValue(size(fonts_.code_size_px, defaults_.code_size_px,
                            kMarkdownDefaultCodeSizePx));
}
