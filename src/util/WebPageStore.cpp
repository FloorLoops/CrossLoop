#include "WebPageStore.h"

#include <Arduino.h>
#include <MD5Builder.h>
#include <Memory.h>

#include <cstring>
#include <ctime>

#include "BookCacheUtils.h"
#include "RecoverableFile.h"
#include "WebTextStream.h"
#include "network/WebUrl.h"

namespace crossloop::web {
namespace {
constexpr char MAGIC[8] = {'C', 'L', 'W', 'E', 'B', '0', '2', '\n'};

void put32(uint8_t* out, uint32_t value) {
  for (int i = 0; i < 4; ++i) out[i] = static_cast<uint8_t>(value >> (8 * i));
}
uint32_t get32(const uint8_t* in) {
  uint32_t value = 0;
  for (int i = 0; i < 4; ++i) value |= static_cast<uint32_t>(in[i]) << (8 * i);
  return value;
}
bool validKey(const std::string& key) {
  return key.size() == 32 && key.find_first_not_of("0123456789abcdef") == std::string::npos;
}
struct PageMetadata {
  uint32_t textBytes;
  uint32_t links;
  int64_t syncedAt;
  uint32_t bodyOffset;
  uint16_t linkBytes;
};
bool readHeader(HalFile& file, char* url, PageMetadata& info) {
  uint8_t header[32];
  if (file.read(header, sizeof(header)) != sizeof(header) || memcmp(header, MAGIC, 6) ||
      (header[6] != '1' && header[6] != '2') || header[7] != '\n')
    return false;
  info.linkBytes = header[6] == '1' ? LEGACY_LINK_BYTES : LINK_BYTES;
  info.bodyOffset = HEADER_BYTES + MAX_LINKS * info.linkBytes;
  info.textBytes = get32(header + 8);
  info.links = get32(header + 12);
  const uint64_t epoch = static_cast<uint64_t>(get32(header + 16)) | (static_cast<uint64_t>(get32(header + 20)) << 32);
  info.syncedAt = epoch >= 1735689600 && epoch < 4102444800 ? static_cast<int64_t>(epoch) : 0;
  if (info.textBytes > MAX_TEXT || info.links > MAX_LINKS || file.size() != info.bodyOffset + info.textBytes ||
      file.read(url, 1025) != 1025 || url[1024] != 0)
    return false;
  return validUrl(url);
}
bool openStoredPage(const std::string& key, HalFile& file, char* url, PageMetadata& metadata) {
  const auto path = pagePath(key);
  if (path.empty()) return false;
  file = Storage.open(path.c_str());
  if (file && readHeader(file, url, metadata)) return true;
  if (file) file.close();
  file = Storage.open((path + ".bak").c_str());
  return file && readHeader(file, url, metadata);
}
struct ImportContext {
  HalFile output;
  char url[MAX_URL + 1]{};
  uint32_t textBytes = 0;
};
bool writeText(void* context, const char* text, size_t length) {
  auto& state = *static_cast<ImportContext*>(context);
  if (length > MAX_TEXT - state.textBytes || state.output.write(text, length) != length) return false;
  state.textBytes += static_cast<uint32_t>(length);
  return true;
}
}  // namespace

bool listPageKeys(PageKeys& keys, unsigned first) {
  keys.count = 0;
  keys.more = false;
  auto directory = Storage.open(CACHE_DIRECTORY);
  if (!directory) return !Storage.exists(CACHE_DIRECTORY);
  if (!directory.isDirectory()) return false;
  for (auto file = directory.openNextFile(); file; file = directory.openNextFile()) {
    if (file.isDirectory()) continue;
    char name[48]{};
    file.getName(name, sizeof(name));
    const auto length = strlen(name);
    if (!((length == 36 && !strcmp(name + 32, ".web")) || (length == 40 && !strcmp(name + 32, ".web.bak")))) continue;
    name[32] = 0;
    if (strspn(name, "0123456789abcdef") != 32) continue;
    // The primary owns the slot even when the backup is the readable copy.
    // A backup without a primary still appears. Decide before skipping rows
    // so a pair split across directory windows cannot consume two slots.
    if (length == 40) {
      const auto path = pagePath(name);
      auto primary = Storage.open(path.c_str());
      if (!primary && Storage.exists(path.c_str())) return false;
      if (primary && !primary.isDirectory()) continue;
    }
    if (first) {
      --first;
      continue;
    }
    if (keys.count == MAX_PAGES) {
      keys.more = true;
      break;
    }
    memcpy(keys.values[keys.count++], name, 33);
  }
  return true;
}

std::string pageKey(const std::string& url) {
  MD5Builder digest;
  digest.begin();
  digest.add(reinterpret_cast<const uint8_t*>(url.data()), url.size());
  digest.calculate();
  return digest.toString().c_str();
}
std::string pagePath(const std::string& key) {
  return validKey(key) ? std::string(CACHE_DIRECTORY) + "/" + key + ".web" : std::string{};
}
bool readPageInfo(const std::string& key, PageInfo& info) {
  HalFile file;
  return openPageFile(key, file, info);
}
bool openPageFile(const std::string& key, HalFile& file, PageInfo& info) {
  PageMetadata metadata{};
  if (!openStoredPage(key, file, info.url, metadata)) return false;
  info.links = metadata.links;
  info.textBytes = metadata.textBytes;
  info.syncedAt = metadata.syncedAt;
  info.bodyOffset = metadata.bodyOffset;
  info.linkBytes = metadata.linkBytes;
  return true;
}
bool importPage(const std::string& rawPath, const std::string& url, bool plainText, std::string& key) {
  if (!validUrl(url) || !Storage.ensureDirectoryExists(CACHE_DIRECTORY)) return false;
  auto input = Storage.open(rawPath.c_str());
  if (!input || input.size() > 512 * 1024) return false;
  auto context = makeUniqueNoThrow<ImportContext>();
  auto buffer = makeUniqueNoThrow<char[]>(1024);
  if (!context || !buffer) return false;
  auto parser = makeUniqueNoThrow<WebTextStream>(WebTextStream::Sink{context.get(), writeText}, plainText);
  if (!parser) return false;
  const std::string nextKey = pageKey(url);
  const std::string destination = pagePath(nextKey);
  const std::string temporary = destination + ".part";
  if (!Storage.openFileForWrite("WEB", temporary, context->output)) return false;
  ScopedCleanup cleanup{[&] {
    if (context->output) context->output.close();
    Storage.remove(temporary.c_str());
  }};
  // Preserve the CLWEB02 body offset for existing readers. No new link records are written.
  for (size_t remaining = BODY_OFFSET; remaining;) {
    const size_t count = std::min(remaining, size_t{1024});
    if (context->output.write(buffer.get(), count) != count) return false;
    remaining -= count;
  }
  while (input.available()) {
    const int length = input.read(buffer.get(), 1024);
    if (length <= 0 || !parser->feed(buffer.get(), length)) return false;
    delay(1);
  }
  if (!parser->finish() || !context->textBytes) return false;
  uint8_t header[32]{};
  memcpy(header, MAGIC, sizeof(MAGIC));
  put32(header + 8, context->textBytes);
  const int64_t now = time(nullptr);
  put32(header + 16, static_cast<uint32_t>(now));
  put32(header + 20, static_cast<uint32_t>(now >> 32));
  if (!context->output.seek(0) || context->output.write(header, sizeof(header)) != sizeof(header)) return false;
  memcpy(context->url, url.data(), url.size());
  if (context->output.write(context->url, sizeof(context->url)) != sizeof(context->url) || !context->output.close())
    return false;
  auto previous = Storage.open(destination.c_str());
  PageMetadata metadata{};
  const bool primaryValid = previous && readHeader(previous, context->url, metadata);
  if (previous) previous.close();
  if (!publishRecoverableFile(temporary, destination, primaryValid)) return false;
  key = nextKey;
  return true;
}

bool exportPageText(const std::string& key, std::string& textPath) {
  auto info = makeUniqueNoThrow<PageInfo>();
  auto buffer = makeUniqueNoThrow<uint8_t[]>(1024);
  HalFile source;
  if (!info || !buffer || !openPageFile(key, source, *info) || !Storage.ensureDirectoryExists("/WebPages"))
    return false;
  const std::string destination = std::string("/WebPages/") + key + ".txt";
  const std::string temporary = destination + ".part";
  HalFile output;
  if (!source || !source.seek(info->bodyOffset) || !Storage.openFileForWrite("WEB", temporary, output)) return false;
  ScopedCleanup cleanup{[&] {
    if (output) output.close();
    Storage.remove(temporary.c_str());
  }};
  size_t remaining = info->textBytes;
  while (remaining) {
    const size_t length = std::min(remaining, size_t{1024});
    if (source.read(buffer.get(), length) != static_cast<int>(length) || output.write(buffer.get(), length) != length)
      return false;
    remaining -= length;
  }
  if (!output.close() || !publishRecoverableFile(temporary, destination, Storage.exists(destination.c_str())))
    return false;
  clearBookCache(destination);
  textPath = destination;
  return true;
}
}  // namespace crossloop::web
