#include "md_task_list.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace {

// md4c-html emits exactly these strings (HTML mode, not XHTML); "partial"
// ([~]) and "dropped" ([-]) come from the local patch in
// 3rdparty/patches/md4c.
constexpr std::string_view kInputChecked =
    "<input type=\"checkbox\" class=\"task-list-item-checkbox\" disabled "
    "checked>";
constexpr std::string_view kInputUnchecked =
    "<input type=\"checkbox\" class=\"task-list-item-checkbox\" disabled>";
constexpr std::string_view kSpanChecked =
    "<span class=\"task-list-item-checkbox checked\">✓</span>";
constexpr std::string_view kInputPartial =
    "<input type=\"checkbox\" class=\"task-list-item-checkbox partial\" "
    "disabled>";
constexpr std::string_view kSpanUnchecked =
    "<span class=\"task-list-item-checkbox\"></span>";
constexpr std::string_view kSpanPartial =
    "<span class=\"task-list-item-checkbox partial\">−</span>";
constexpr std::string_view kInputDropped =
    "<input type=\"checkbox\" class=\"task-list-item-checkbox dropped\" "
    "disabled>";
constexpr std::string_view kSpanDropped =
    "<span class=\"task-list-item-checkbox dropped\"></span>";
constexpr std::string_view kParagraphOpen = "<p>";

}  // namespace

std::string ApplyTaskListCheckboxes(std::string_view html) {
  std::string out;
  constexpr std::string_view kPrefix =
      "<input type=\"checkbox\" class=\"task-list-item-checkbox";
  if (html.find(kPrefix) == std::string_view::npos) {
    return std::string(html);
  }
  out.reserve(html.size() + 64);
  std::size_t pos = 0;
  while (pos < html.size()) {
    const std::size_t hit = html.find(kPrefix, pos);
    if (hit == std::string_view::npos) {
      break;
    }
    out.append(html.substr(pos, hit - pos));
    const std::string_view rest = html.substr(hit);
    std::string_view span;
    std::size_t input_size = 0;
    if (rest.substr(0, kInputChecked.size()) == kInputChecked) {
      span = kSpanChecked;
      input_size = kInputChecked.size();
    } else if (rest.substr(0, kInputDropped.size()) == kInputDropped) {
      span = kSpanDropped;
      input_size = kInputDropped.size();
    } else if (rest.substr(0, kInputPartial.size()) == kInputPartial) {
      span = kSpanPartial;
      input_size = kInputPartial.size();
    } else if (rest.substr(0, kInputUnchecked.size()) == kInputUnchecked) {
      span = kSpanUnchecked;
      input_size = kInputUnchecked.size();
    } else {
      // Raw HTML that only looks similar: leave it to the author.
      out.append(kPrefix);
      pos = hit + kPrefix.size();
      continue;
    }
    pos = hit + input_size;
    // In a loose list md4c opens the item's <p> after the box, so the box
    // would stand on a line of its own; GitHub puts it inside the paragraph.
    if (html.substr(pos, kParagraphOpen.size()) == kParagraphOpen) {
      out.append(kParagraphOpen);
      pos += kParagraphOpen.size();
    }
    out.append(span);
  }
  out.append(html.substr(pos));
  return out;
}
