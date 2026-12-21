#ifndef FILE_TESTS_MARKDOWN_MARKDOWN_TEST_WAIT_H_
#define FILE_TESTS_MARKDOWN_MARKDOWN_TEST_WAIT_H_

#include <QSignalSpy>
#include <QTest>

#include "markdown_view.h"

// Create the waiter before triggering a render, or the synchronous commit of a
// cache hit or an empty document is missed.
class RenderWaiter {
 public:
  explicit RenderWaiter(MarkdownView* view)
      : spy_(view, &MarkdownView::renderFinished) {}

  bool Wait(int timeout_ms = 60000) {
    if (spy_.count() > 0) {
      return true;
    }
    return spy_.wait(timeout_ms);
  }

 private:
  QSignalSpy spy_;
};

#endif  // FILE_TESTS_MARKDOWN_MARKDOWN_TEST_WAIT_H_
