#include "SavedPageReaderActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "components/UITheme.h"
#include "fontIds.h"
#include "util/WebPageStore.h"
#include "util/WebTextLayout.h"

namespace fui = freeink::ui;
namespace {
constexpr int TOP = 64;
constexpr int BOTTOM = 96;
constexpr int SIDE = 20;
constexpr fui::ActionId CLOSE = 1;
constexpr fui::ActionId PREVIOUS = 2;
constexpr fui::ActionId NEXT = 3;
}  // namespace

int SavedPageReaderActivity::textWidth(size_t start, size_t end) {
  const char saved = text[end];
  text[end] = 0;
  const int width = renderer.getTextWidth(UI_12_FONT_ID, text + start);
  text[end] = saved;
  return width;
}
bool SavedPageReaderActivity::loadPage() {
  lineCount = 0;
  if (!file || offsets[currentPage] > textBytes || !file.seek(bodyOffset + offsets[currentPage])) return false;
  const size_t wanted = std::min<size_t>(sizeof(text) - 1, textBytes - offsets[currentPage]);
  const int read = file.read(text, wanted);
  if (read < 0 || static_cast<size_t>(read) != wanted) return false;
  const size_t length = crossloop::web::prepareChunk(text, wanted, offsets[currentPage] + wanted == textBytes);
  text[length] = 0;
  const int width = renderer.getScreenWidth() - 2 * SIDE;
  const int height = std::max(1, renderer.getLineHeight(UI_12_FONT_ID) + 4);
  const unsigned maxLines =
      std::min<unsigned>(lines.size(), std::max(0, renderer.getScreenHeight() - TOP - BOTTOM) / height);
  size_t pos = 0;
  while (pos < length && lineCount < maxLines) {
    const auto span = crossloop::web::wrapLine(std::string_view(text + pos, length - pos), width,
                                               [this, pos](size_t n) { return textWidth(pos, pos + n); });
    if (!span.consumed) return false;
    lines[lineCount++] = {static_cast<uint16_t>(pos), static_cast<uint16_t>(span.length)};
    pos += span.consumed;
  }
  nextOffset = offsets[currentPage] + pos;
  return wanted == 0 || pos > 0;
}
void SavedPageReaderActivity::onEnter() {
  Activity::onEnter();
  resetUi();
  app.on(CLOSE, action, this);
  app.on(PREVIOUS, action, this);
  app.on(NEXT, action, this);
  app.setScreen(controls, this);
  auto info = makeUniqueNoThrow<crossloop::web::PageInfo>();
  failed = !info || !crossloop::web::openPageFile(key, file, *info);
  if (!info)
    LOG_ERR("WEB", "Page metadata allocation failed: %u bytes",
            static_cast<unsigned>(sizeof(crossloop::web::PageInfo)));
  if (!failed) {
    textBytes = info->textBytes;
    bodyOffset = info->bodyOffset;
  }
  {
    RenderLock lock(*this);
    if (!failed) failed = !loadPage();
  }
  requestUpdate();
}
void SavedPageReaderActivity::onExit() {
  closeRouting();
  if (file) file.close();
  Activity::onExit();
}
void SavedPageReaderActivity::turn(int direction) {
  RenderLock lock(*this);
  if (failed || (direction < 0 && currentPage == 0) ||
      (direction > 0 && (nextOffset >= textBytes || size_t{currentPage} + 1 >= offsets.size())))
    return;
  closeRouting();
  if (direction > 0)
    offsets[++currentPage] = nextOffset;
  else
    --currentPage;
  failed = !loadPage();
  requestUpdate();
}
void SavedPageReaderActivity::action(const fui::ActionEvent& event, void* user) {
  auto& self = *static_cast<SavedPageReaderActivity*>(user);
  self.app.clearTapFlash();
  if (event.action == CLOSE) {
    finish();
  } else if (event.action == PREVIOUS || event.action == NEXT) {
    self.turn(event.action == PREVIOUS ? -1 : 1);
  }
}
void SavedPageReaderActivity::loop() {
  const auto touch = routeTouch(mappedInput);
  if (touch.routed && app.invalidated()) requestUpdate();
  if (touch) return;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      mappedInput.wasReleased(MappedInputManager::Button::Confirm))
    finish();
  else if (mappedInput.wasReleased(MappedInputManager::Button::NavNext))
    turn(1);
  else if (mappedInput.wasReleased(MappedInputManager::Button::NavPrevious))
    turn(-1);
}
void SavedPageReaderActivity::controls(UiScreen& screen, void* user) {
  auto& self = *static_cast<SavedPageReaderActivity*>(user);
  const int width = self.renderer.getScreenWidth();
  const int y = self.renderer.getScreenHeight() - 52;
  const int third = (width - 2 * SIDE) / 3;
  const char* labels[] = {tr(STR_BACK), tr(STR_PREV_PAGE), tr(STR_NEXT_PAGE)};
  const fui::ActionId actions[] = {CLOSE, PREVIOUS, NEXT};
  for (int i = 0; i < 3; ++i) {
    fui::ButtonProps button;
    button.label = labels[i];
    button.action = actions[i];
    button.inputMask = fui::InputTouch;
    button.enabled = i == 0 || (!self.failed && (i == 1 ? self.currentPage > 0
                                                        : self.nextOffset < self.textBytes &&
                                                              size_t{self.currentPage} + 1 < self.offsets.size()));
    button.text = screen.theme().bodyText;
    fui::button(
        screen.frame(),
        fui::Rect{static_cast<int16_t>(SIDE + i * third), static_cast<int16_t>(y), static_cast<int16_t>(third - 4), 42},
        button);
  }
}
void SavedPageReaderActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 tr(STR_WEB_SAVED));
  if (failed)
    renderer.drawText(UI_12_FONT_ID, SIDE, TOP, tr(STR_FILE_OPEN_FAILED));
  else {
    const int height = renderer.getLineHeight(UI_12_FONT_ID) + 4;
    for (unsigned i = 0; i < lineCount; ++i) {
      const auto& line = lines[i];
      const size_t end = line.offset + line.length;
      const char saved = text[end];
      text[end] = 0;
      renderer.drawText(UI_12_FONT_ID, SIDE, TOP + i * height, text + line.offset);
      text[end] = saved;
    }
    char position[96];
    snprintf(position, sizeof(position), tr(STR_WEB_PAGE_NUMBER), static_cast<unsigned>(currentPage + 1));
    const bool limitReached = nextOffset < textBytes && size_t{currentPage} + 1 >= offsets.size();
    renderer.drawText(UI_10_FONT_ID, SIDE, renderer.getScreenHeight() - 82,
                      limitReached ? tr(STR_WEB_PAGE_LIMIT) : position);
  }
  renderUi();
  renderer.displayBuffer();
}
