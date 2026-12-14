#include "SavedItemsActivity.h"
#if CROSSLOOP_DREAM_OS
#include <HalStorage.h>
#include <I18n.h>
#include <Memory.h>

#include "activities/util/ConfirmationActivity.h"
#include "components/UITheme.h"
#include "components/UiTextBand.h"

namespace fui = freeink::ui;
namespace saved = crossloop::saved;
const char* SavedItemsActivity::headerTitle() const {
  return kind == saved::Kind::Web ? tr(STR_ARCHIVED_ADDRESSES) : tr(STR_DREAM_PINNED_BOOKS);
}
void SavedItemsActivity::onEnter() {
  UiListActivity::onEnter();
  reload();
}
void SavedItemsActivity::onExit() {
  closeRouting();
  count = 0;
  Activity::onExit();
}
void SavedItemsActivity::reload() {
  RenderLock lock(*this);
  closeRouting();
  count = 0;
  failed = !saved::load(listing);
  if (!failed)
    for (unsigned i = 0; i < listing.count; ++i) {
      const auto& entry = listing.rows[i];
      if (entry.kind != kind) continue;
      ordinals[count] = static_cast<uint8_t>(i);
      rows[count] = {};
      rows[count].label = entry.title;
      rows[count].subtitle = entry.hint;
      rows[count].actionValue = static_cast<int16_t>(count);
      ++count;
    }
  nav.reset();
  requestUpdate();
}
void SavedItemsActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  const auto help = kind == saved::Kind::Web ? (count ? StrId::STR_ARCHIVED_HELP : StrId::STR_ARCHIVED_EMPTY)
                                             : (count ? StrId::STR_DREAM_SAVED_HELP : StrId::STR_DREAM_PINS_EMPTY);
  uiTextBand(screen, failed ? tr(STR_DREAM_SAVED_FAILED) : I18N.get(help), screen.theme().smallText, 3);
  fui::ListProps props;
  props.items = rows;
  props.count = count;
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;
  props.labelText = screen.theme().bodyText;
  props.labelText.maxLines = 2;
  props.subtitleText = screen.theme().smallText;
  props.subtitleText.maxLines = 1;
  syncListViewport(screen, props);
  screen.list(props);
}
bool SavedItemsActivity::resolveRow(int index) {
  if (failed || index < 0 || index >= count) return false;
  app.clearTapFlash();
  if (saved::resolve(listing, ordinals[index], selected) && selected.kind == kind) return true;
  reload();
  RenderLock lock(*this);
  GUI.drawPopup(renderer, tr(STR_DREAM_SAVED_FAILED));
  return false;
}
void SavedItemsActivity::activateIndex(int index) {
  if (kind == saved::Kind::Web) {
    onRowLongPress(index);
    return;
  }
  if (!resolveRow(index)) return;
  auto file = Storage.open(selected.target);
  if (!file || file.isDirectory()) {
    RenderLock lock(*this);
    GUI.drawPopup(renderer, tr(STR_DREAM_BOOK_MISSING));
    return;
  }
  file.close();
  onSelectBook(selected.target);
}
void SavedItemsActivity::onRowLongPress(int index) {
  if (!resolveRow(index)) return;
  const auto* prompt = kind == saved::Kind::Web ? tr(STR_ARCHIVED_REMOVE) : tr(STR_DREAM_REMOVE_SAVED_CONFIRM);
  auto confirmation =
      makeUniqueNoThrow<ConfirmationActivity>(renderer, mappedInput, tr(STR_DREAM_REMOVE_SAVED), prompt);
  if (!confirmation) {
    LOG_ERR("SAVED", "Cannot allocate confirmation");
    RenderLock lock(*this);
    GUI.drawPopup(renderer, tr(STR_MEMORY_ERROR));
    return;
  }
  startActivityForResult(std::move(confirmation), [this](const ActivityResult& result) {
    if (result.isCancelled) return;
    const bool savedOk = saved::unpin(kind, selected.target) == saved::Result::Removed;
    reload();
    if (!savedOk) {
      RenderLock lock(*this);
      GUI.drawPopup(renderer, tr(STR_DREAM_SAVED_FAILED));
    }
  });
}
bool SavedItemsActivity::handleButtons() {
  if (mappedInput.wasLongPressed(MappedInputManager::Button::Confirm, 1000)) {
    onRowLongPress(nav.selected);
    return true;
  }
  return UiListActivity::handleButtons();
}
#endif
