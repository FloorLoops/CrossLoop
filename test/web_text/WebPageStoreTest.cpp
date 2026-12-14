#include <iostream>

#include "util/WebPageStore.h"

int checks = 0, failures = 0, invalidations = 0;
#define CHECK(x)                             \
  do {                                       \
    ++checks;                                \
    if (!(x)) {                              \
      ++failures;                            \
      std::cerr << __LINE__ << ": " #x "\n"; \
    }                                        \
  } while (0)
void clearBookCache(const std::string&) { ++invalidations; }
void raw(const std::string& value) { fake::files["/raw"] = std::vector<uint8_t>(value.begin(), value.end()); }
void resetFailures() {
  fake::writesLeft = -1;
  fake::failReplace = fake::failClose = false;
  fake::shortReadAt = -1;
  fake::renameFailure = fake::renameCalls = 0;
}
int main() {
  using namespace crossloop::web;
  const std::string url = "https://example.com/a/index.html";
  std::string key;
  PageKeys keys;
  CHECK(listPageKeys(keys) && keys.count == 0);
  fake::files[CACHE_DIRECTORY] = {};
  CHECK(!listPageKeys(keys));
  fake::directory = CACHE_DIRECTORY;
  CHECK(listPageKeys(keys) && keys.count == 0);
  raw("<p>First page</p><a href='../next'>Next</a>");
  CHECK(importPage("/raw", url, false, key));
  PageInfo info;
  CHECK(readPageInfo(key, info));
  CHECK(std::string(info.url) == url);
  CHECK(info.links == 0);
  CHECK(info.bodyOffset == BODY_OFFSET && info.linkBytes == LINK_BYTES);
  HalFile indexed;
  CHECK(openPageFile(key, indexed, info));
  CHECK(!readPageInfo("../other", info));
  std::string text;
  CHECK(exportPageText(key, text));
  CHECK(invalidations == 1);
  CHECK(std::string(fake::files[text].begin(), fake::files[text].end()) == "First page\nNext");
  const auto saved = fake::files[pagePath(key)];
  const auto savedText = fake::files[text];
  CHECK(listPageKeys(keys) && keys.count == 1 && keys.values[0] == key);
  fake::files[pagePath(key) + ".bak"] = saved;
  fake::files[pagePath(key) + ".part"] = saved;
  fake::files[std::string(CACHE_DIRECTORY) + "/" + std::string(32, 'z') + ".web"] = {};
  CHECK(listPageKeys(keys) && keys.count == 1 && keys.values[0] == key);
  fake::files.erase(pagePath(key) + ".bak");
  fake::files.erase(pagePath(key) + ".part");

  CHECK(!readPageInfo(std::string(32, 'a'), info));  // Missing files must not close a default handle.
  // Read a genuine v1 layout after upgrading, including fallback and text export.
  auto legacy = saved;
  legacy[6] = '1';
  legacy[12] = 1;
  for (size_t i = MAX_LINKS; i-- > 0;) {
    const size_t position = HEADER_BYTES + i * LINK_BYTES + LEGACY_LINK_BYTES;
    legacy.erase(legacy.begin() + position, legacy.begin() + position + 4);
  }
  fake::files[pagePath(key)] = legacy;
  CHECK(readPageInfo(key, info));
  CHECK(info.bodyOffset == HEADER_BYTES + MAX_LINKS * LEGACY_LINK_BYTES);
  CHECK(info.links == 1 && info.linkBytes == LEGACY_LINK_BYTES);
  CHECK(exportPageText(key, text) && fake::files[text] == savedText);
  fake::files[pagePath(key)] = saved;
  // Existing v2 link records are skipped regardless of their contents.
  fake::files[pagePath(key)][12] = 1;
  for (int i = 0; i < 4; ++i) fake::files[pagePath(key)][HEADER_BYTES + LEGACY_LINK_BYTES + i] = 255;
  CHECK(readPageInfo(key, info) && info.links == 1);
  CHECK(exportPageText(key, text) && fake::files[text] == savedText);
  fake::files[pagePath(key)] = saved;
  for (int point : {0, 1, 1024, static_cast<int>(BODY_OFFSET - 1), static_cast<int>(BODY_OFFSET + 5)}) {
    raw("<p>Second page with changed content</p>");
    fake::writesLeft = point;
    CHECK(!importPage("/raw", url, false, key));
    CHECK(fake::files[pagePath(key)] == saved);
    resetFailures();
  }
  fake::failClose = true;
  CHECK(!importPage("/raw", url, false, key));
  CHECK(fake::files[pagePath(key)] == saved);
  resetFailures();
  fake::failReplace = true;
  CHECK(!importPage("/raw", url, false, key));
  CHECK(fake::files[pagePath(key)] == saved);
  fake::files[pagePath(key)] = saved;
  resetFailures();
  // The second rename fails after the old primary became a backup.
  fake::renameFailure = 2;
  CHECK(!importPage("/raw", url, false, key));
  CHECK(readPageInfo(key, info));
  CHECK(fake::files[pagePath(key)] == saved);
  resetFailures();
  // Simulated power interruption with only the previous complete .bak left.
  fake::files[pagePath(key) + ".bak"] = saved;
  fake::files.erase(pagePath(key));
  CHECK(listPageKeys(keys) && keys.count == 1 && keys.values[0] == key);
  CHECK(readPageInfo(key, info));
  CHECK(info.links == 0);
  CHECK(exportPageText(key, text));
  CHECK(fake::files[text] == savedText);
  fake::files[pagePath(key)] = saved;
  fake::files.erase(pagePath(key) + ".bak");
  raw(std::string(MAX_TEXT + 1, 'x'));
  CHECK(!importPage("/raw", url, true, key));
  CHECK(fake::files[pagePath(key)] == saved);
  fake::writesLeft = 5;
  CHECK(!exportPageText(key, text));
  CHECK(fake::files[text] == savedText);
  resetFailures();
  fake::files[pagePath(key)].pop_back();
  CHECK(!readPageInfo(key, info));
  fake::files[pagePath(key)] = saved;
  fake::files[pagePath(key)][12] = 33;
  CHECK(!readPageInfo(key, info));
  fake::files[pagePath(key)] = saved;
  fake::files[pagePath(key)][0] = 'X';
  CHECK(!readPageInfo(key, info));
  // Legacy cards may exceed the current admission limit. A bad first
  // file and an adjacent .bak must not make the 33rd key inaccessible.
  fake::files.clear();
  fake::files[CACHE_DIRECTORY] = {};
  for (unsigned i = 0; i < MAX_PAGES; ++i) {
    char page[33]{};
    snprintf(page, sizeof(page), "%032x", i);
    fake::files[pagePath(page)] = {};
  }
  const std::string firstKey(32, '0');
  const std::string lastKey(32, 'f');
  fake::files[pagePath(firstKey) + ".bak"] = {};
  CHECK(listPageKeys(keys) && keys.count == MAX_PAGES && !keys.more);
  CHECK(!readPageInfo(keys.values[0], info));
  fake::files[pagePath(lastKey) + ".bak"] = saved;
  CHECK(listPageKeys(keys) && keys.count == MAX_PAGES && keys.more);
  CHECK(listPageKeys(keys, MAX_PAGES) && keys.count == 1 && !keys.more && lastKey == keys.values[0]);
  CHECK(readPageInfo(keys.values[0], info) && info.url == url);
  fake::files[pagePath(lastKey)] = saved;
  CHECK(listPageKeys(keys, MAX_PAGES) && keys.count == 1 && !keys.more && lastKey == keys.values[0]);
  CHECK(listPageKeys(keys, MAX_PAGES * 2) && keys.count == 0 && !keys.more);
  CHECK(listPageKeys(keys) && keys.count == MAX_PAGES && keys.more && firstKey == keys.values[0]);
  std::cout << checks << " web storage checks; " << failures << " failures\n";
  return failures ? 1 : 0;
}
