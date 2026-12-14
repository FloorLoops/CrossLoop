#include "SavedPagesActivity.h"

#include <HalStorage.h>
#include <Memory.h>

#include "SavedPageReaderActivity.h"
#include "activities/home/FileBrowserActivity.h"
#if CROSSLOOP_DREAM_OS
#include "activities/library/SavedItemsActivity.h"
#endif
#include "activities/util/ConfirmationActivity.h"
#include "components/UITheme.h"
#include "components/UiTextBand.h"
#include "util/PersonalCache.h"

namespace fui = freeink::ui;
namespace pages = crossloop::web;

void SavedPagesActivity::onEnter() {
  UiListActivity::onEnter();
  showSaved();
}
void SavedPagesActivity::onExit() {
  closeRouting();
  Activity::onExit();
}
const char* SavedPagesActivity::headerTitle() const { return tr(STR_WEB_SAVED); }
void SavedPagesActivity::setRow(int index, const char* label) {
  snprintf(labels[index], sizeof(labels[index]), "%s", label);
  rows[index] = {};
  rows[index].label = labels[index];
  rows[index].actionValue = static_cast<int16_t>(index);
}
void SavedPagesActivity::message(StrId id) {
  RenderLock lock(*this);
  status = id;
  requestUpdate();
}
void SavedPagesActivity::showSaved(unsigned first) {
  RenderLock lock(*this);
  closeRouting();
  screen = Screen::List;
  nav.reset();
  count = 1;
  firstPage = first;
  nextRow = previousRow = -1;
  setRow(0, tr(STR_PERSONAL_READ_LATER));
  if (!pages::listPageKeys(keys, first)) {
    status = StrId::STR_FILE_OPEN_FAILED;
    requestUpdate();
    return;
  }
  for (unsigned i = 0; i < keys.count; ++i) {
    const bool valid = pages::readPageInfo(keys.values[i], page);
    setRow(count++, valid ? page.url : tr(STR_FILE_OPEN_FAILED));
  }
  if (firstPage) {
    previousRow = count;
    setRow(count++, tr(STR_PREV_PAGE));
  }
  if (keys.more) {
    nextRow = count;
    setRow(count++, tr(STR_NEXT_PAGE));
  }
#if CROSSLOOP_DREAM_OS
  if (crossloop::saved::hasArchivedAddresses()) setRow(count++, tr(STR_ARCHIVED_ADDRESSES));
#endif
  status = keys.count ? StrId::STR_WEB_OFFLINE : StrId::STR_WEB_NO_SAVED;
  requestUpdate();
}
void SavedPagesActivity::showPage(int index) {
  RenderLock lock(*this);
  closeRouting();
  selectedPage = index;
  const bool valid = pages::readPageInfo(keys.values[index], page);
  screen = Screen::Actions;
  nav.reset();
  count = 3;
  setRow(0, tr(STR_WEB_READ_PAGE));
  setRow(1, tr(STR_WEB_EXPORT));
  setRow(2, tr(STR_WEB_DELETE_PAGE));
  rows[0].enabled = rows[1].enabled = valid;
  status = valid ? StrId::STR_WEB_OFFLINE : StrId::STR_FILE_OPEN_FAILED;
  requestUpdate();
}
void SavedPagesActivity::removePage() {
  const std::string key = keys.values[selectedPage];
  auto confirm = makeUniqueNoThrow<ConfirmationActivity>(renderer, mappedInput, tr(STR_WEB_DELETE_PAGE),
                                                         rows[0].enabled ? page.url : key.c_str());
  if (!confirm) {
    message(StrId::STR_MEMORY_ERROR);
    return;
  }
  startActivityForResult(std::move(confirm), [this, key](const ActivityResult& result) {
    if (result.isCancelled) return;
    const auto path = pages::pagePath(key);
    const auto backup = path + ".bak";
    if (path.empty() || (Storage.exists(backup.c_str()) && !Storage.remove(backup.c_str())) ||
        (Storage.exists(path.c_str()) && !Storage.remove(path.c_str()))) {
      message(StrId::STR_FILE_OPEN_FAILED);
      return;
    }
    showSaved();
  });
}
void SavedPagesActivity::activateIndex(int index) {
  if (index < 0 || index >= count) return;
  app.clearTapFlash();
  if (screen == Screen::List) {
    if (index == nextRow) {
      showSaved(firstPage + pages::MAX_PAGES);
      return;
    }
    if (index == previousRow) {
      showSaved(firstPage - pages::MAX_PAGES);
      return;
    }
#if CROSSLOOP_DREAM_OS
    if (index > static_cast<int>(keys.count)) {
      auto archived = makeUniqueNoThrow<SavedItemsActivity>(renderer, mappedInput, crossloop::saved::Kind::Web);
      if (archived)
        startActivityForResult(std::move(archived), [this](const ActivityResult&) { showSaved(); });
      else
        message(StrId::STR_MEMORY_ERROR);
      return;
    }
#endif
    if (index) {
      showPage(index - 1);
      return;
    }
    if (!Storage.ensureDirectoryExists("/WebPages")) {
      message(StrId::STR_FILE_OPEN_FAILED);
      return;
    }
    auto files = makeUniqueNoThrow<FileBrowserActivity>(renderer, mappedInput, "/WebPages");
    if (files)
      startActivityForResult(std::move(files), nullptr);
    else
      message(StrId::STR_MEMORY_ERROR);
    return;
  }
  if (!rows[index].enabled) return;
  if (index == 0) {
    auto reader = makeUniqueNoThrow<SavedPageReaderActivity>(renderer, mappedInput, keys.values[selectedPage]);
    if (reader)
      startActivityForResult(std::move(reader), nullptr);
    else
      message(StrId::STR_MEMORY_ERROR);
  } else if (index == 1) {
    std::string path;
    message(pages::exportPageText(keys.values[selectedPage], path) ? StrId::STR_WEB_EXPORTED
                                                                   : StrId::STR_WEB_SAVE_FAILED);
  } else if (index == 2) {
    removePage();
  }
}
void SavedPagesActivity::onBackButton() {
  if (screen == Screen::Actions)
    showSaved(firstPage);
  else if (firstPage)
    showSaved(firstPage - pages::MAX_PAGES);
  else
    finish();
}
void SavedPagesActivity::buildScreen(UiScreen& view) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  view.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                              static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  uiTextBand(view, I18N.get(status), view.theme().smallText, 2);
  if (screen == Screen::Actions && rows[0].enabled) {
    char timestamp[32]{};
    crossloop::personal::formatSyncTime(static_cast<uint32_t>(page.syncedAt), timestamp, sizeof(timestamp));
    if (timestamp[0]) uiTextBand(view, timestamp, view.theme().smallText);
  }
  view.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  fui::ListProps props;
  props.items = rows;
  props.count = count;
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncListViewport(view, props);
  view.list(props);
}
