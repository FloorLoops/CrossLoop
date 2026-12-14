#pragma once

#include <I18n.h>

#include "activities/UiListActivity.h"
#include "util/WebPageStore.h"

class SavedPagesActivity final : public UiListActivity {
 public:
  SavedPagesActivity(GfxRenderer& renderer, MappedInputManager& input)
      : UiListActivity("SavedPages", renderer, input) {}
  void onEnter() override;
  void onExit() override;

 private:
  enum class Screen { List, Actions };
  int listCount() const override { return count; }
  const char* headerTitle() const override;
  void buildScreen(UiScreen& view) override;
  void activateIndex(int index) override;
  void onBackButton() override;
  void showSaved(unsigned first = 0);
  void showPage(int index);
  void removePage();
  void setRow(int index, const char* label);
  void message(StrId id);

  Screen screen = Screen::List;
  StrId status = StrId::STR_WEB_NO_SAVED;
  crossloop::web::PageInfo page;
  crossloop::web::PageKeys keys;
  // Read Later, previous, next and archived addresses are separate rows.
  freeink::ui::ListItem rows[crossloop::web::MAX_PAGES + 4]{};
  char labels[crossloop::web::MAX_PAGES + 4][128]{};
  unsigned firstPage = 0;
  int nextRow = -1;
  int previousRow = -1;
  int count = 0;
  int selectedPage = 0;
};
