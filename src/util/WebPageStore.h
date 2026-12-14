#pragma once

#include <HalStorage.h>

#include <cstdint>
#include <string>

namespace crossloop::web {
constexpr size_t MAX_LINKS = 32;
constexpr size_t MAX_TEXT = 256 * 1024;
constexpr size_t LEGACY_LINK_BYTES = 1025 + 128;
constexpr size_t LINK_BYTES = LEGACY_LINK_BYTES + 4;
constexpr size_t HEADER_BYTES = 32 + 1025;
constexpr size_t BODY_OFFSET = HEADER_BYTES + MAX_LINKS * LINK_BYTES;
constexpr char CACHE_DIRECTORY[] = "/.crosspoint/web";

constexpr size_t MAX_PAGES = 32;
struct PageKeys {
  char values[MAX_PAGES][33]{};
  unsigned count = 0;
  bool more = false;
};

bool listPageKeys(PageKeys& keys, unsigned first = 0);

struct PageInfo {
  char url[1025]{};
  uint32_t textBytes = 0;
  uint32_t links = 0;
  int64_t syncedAt = 0;
  uint32_t bodyOffset = BODY_OFFSET;
  uint16_t linkBytes = LINK_BYTES;
};

std::string pageKey(const std::string& url);
std::string pagePath(const std::string& key);
bool readPageInfo(const std::string& key, PageInfo& info);
bool openPageFile(const std::string& key, HalFile& file, PageInfo& info);
bool importPage(const std::string& rawPath, const std::string& url, bool plainText, std::string& key);
bool exportPageText(const std::string& key, std::string& textPath);
}  // namespace crossloop::web
