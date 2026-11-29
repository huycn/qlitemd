#ifndef FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_WINDOW_H_
#define FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_WINDOW_H_

#include <QMainWindow>
#include <QString>

class MarkdownView;

// One top-level window showing one document. Windows are owned by
// LiteViewerApp and delete themselves on close.
class LiteViewerWindow : public QMainWindow {
  Q_OBJECT

 public:
  explicit LiteViewerWindow(QWidget* parent = nullptr);
  ~LiteViewerWindow() override;

  // Starts loading |path| into this window. Returns false when the file
  // cannot be read; the view then shows the reason.
  bool OpenFile(const QString& path);
  void ShowWelcome();

  MarkdownView* view() const { return view_; }

 private:
  void initUi();
  void initSignals();
  void UpdateTitle();

  MarkdownView* view_ = nullptr;
};

#endif  // FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_WINDOW_H_
