#ifndef FILE_MDHTML_MD_TASK_LIST_H_
#define FILE_MDHTML_MD_TASK_LIST_H_

#include <string>
#include <string_view>

// Replaces md4c's task-list <input type="checkbox"> with a styled span:
//
//   <input type="checkbox" class="task-list-item-checkbox" disabled checked>
//     ->
//   <span class="task-list-item-checkbox checked">✓</span>
//
// With the local md4c patch, a [~] item becomes class "partial" with a minus
// sign and a [-] item class "dropped", left empty; md4c also puts the same
// class on the <li>, so themes can style the dropped item's text.
//
// litehtml does not paint form controls, so the input would vanish. The
// glyph is real text rather than CSS ::before for the same reason callout
// icons are: not every litehtml host implements generated content.
std::string ApplyTaskListCheckboxes(std::string_view html);

#endif  // FILE_MDHTML_MD_TASK_LIST_H_
