#include "SavedItems.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstring>
#include <string_view>

#include "RecoverableFile.h"
#include "network/WebUrl.h"

namespace crossloop::saved {
namespace {
constexpr char PATH[] = "/.crosspoint/crossloop-saved.bin";
constexpr char BACKUP[] = "/.crosspoint/crossloop-saved.bin.bak";
constexpr char TEMP[] = "/.crosspoint/crossloop-saved.bin.part";
constexpr char MAGIC[8] = {'C', 'L', 'S', 'A', 'V', 'E', '1', 0};
constexpr size_t HEADER_BYTES = 16;
static_assert(sizeof(Entry) == 1123);

uint32_t hashBytes(uint32_t hash, const void* source, size_t length) {
  const auto* bytes = static_cast<const uint8_t*>(source);
  for (size_t i = 0; i < length; ++i) hash = (hash ^ bytes[i]) * 16777619u;
  return hash;
}
bool cleanText(const char* text, size_t capacity) {
  const char* end = static_cast<const char*>(memchr(text, 0, capacity));
  if (!end) return false;
  while (text < end) {
    uint32_t value = static_cast<unsigned char>(*text++);
    if (value < 32 || value == 127) return false;
    if (value < 128) continue;
    unsigned extra = value >= 0xc2 && value <= 0xdf   ? 1
                     : value >= 0xe0 && value <= 0xef ? 2
                     : value >= 0xf0 && value <= 0xf4 ? 3
                                                      : 0;
    if (!extra || size_t(end - text) < extra) return false;
    value &= (1u << (6 - extra)) - 1;
    const uint32_t minimum = extra == 1 ? 0x80 : extra == 2 ? 0x800 : 0x10000;
    while (extra--) {
      const unsigned byte = static_cast<unsigned char>(*text++);
      if ((byte & 0xc0) != 0x80) return false;
      value = (value << 6) | (byte & 0x3f);
    }
    if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) return false;
  }
  return true;
}
bool validEntry(const Entry& entry) {
  if (!cleanText(entry.title, sizeof(entry.title)) || !cleanText(entry.target, sizeof(entry.target)) ||
      !entry.title[0] || !entry.target[0])
    return false;
  if (entry.kind == Kind::Web) return web::validUrl(entry.target);
  if (entry.kind != Kind::Book || entry.target[0] != '/') return false;
  const std::string_view path(entry.target);
  return path != "/" && path.find("/../") == path.npos && !path.ends_with("/..") && path.find("/./") == path.npos &&
         !path.ends_with("/.");
}
constexpr uint32_t HASH_SEED = 2166136261u;
enum class ReadStatus { Missing, Invalid, Error, Valid };

// Keep only two disk rows and the hashes needed for duplicate detection.
// The X3 has no PSRAM. A full pair of CLSAVE1 tables would require over 70 KiB.
struct Workspace {
  Entry row;
  Entry other;
  uint32_t targets[CAPACITY]{};
};
static_assert(sizeof(Workspace) <= 2400);
struct Scan {
  Listing* listing = nullptr;
  Entry* selected = nullptr;
  unsigned index = 0;
  Kind kind = Kind::Book;
  const char* target = nullptr;
  int found = -1;
  bool archived = false;
  unsigned count = 0;
  uint32_t checksum = 0;
  const char* source = nullptr;
};

std::unique_ptr<Workspace> allocateWorkspace() {
  auto memory = makeUniqueNoThrow<Workspace>();
  if (!memory) LOG_ERR("SAVED", "Cannot allocate %u bytes", static_cast<unsigned>(sizeof(Workspace)));
  return memory;
}

void shorten(char* output, size_t capacity, std::string_view text) {
  size_t length = std::min(text.size(), capacity - 1);
  if (length < text.size())
    while (length && (static_cast<unsigned char>(text[length]) & 0xc0) == 0x80) --length;
  memcpy(output, text.data(), length);
  output[length] = 0;
}

ReadStatus scan(const char* path, Workspace& work, Scan& result) {
  result.found = -1;
  result.archived = false;
  result.count = 0;
  result.checksum = 0;
  result.source = nullptr;
  auto file = Storage.open(path);
  if (!file) return Storage.exists(path) ? ReadStatus::Error : ReadStatus::Missing;
  if (file.isDirectory()) return ReadStatus::Error;
  uint8_t header[HEADER_BYTES]{};
  if (file.size() < sizeof(header)) return ReadStatus::Invalid;
  if (file.read(header, sizeof(header)) != sizeof(header)) return ReadStatus::Error;
  if (memcmp(header, MAGIC, sizeof(MAGIC)) || header[10] || header[11]) return ReadStatus::Invalid;
  const unsigned count = header[8] | (unsigned(header[9]) << 8);
  if (count > CAPACITY || file.size() != HEADER_BYTES + count * sizeof(Entry)) return ReadStatus::Invalid;
  uint32_t checksum = hashBytes(HASH_SEED, header, 12);
  for (unsigned i = 0; i < count; ++i) {
    auto& row = work.row;
    if (file.read(&row, sizeof(row)) != sizeof(row)) return ReadStatus::Error;
    if (!validEntry(row)) return ReadStatus::Invalid;
    checksum = hashBytes(checksum, &row, sizeof(row));
    work.targets[i] = hashBytes(HASH_SEED, row.target, strlen(row.target));
    for (unsigned j = 0; j < i; ++j) {
      if (work.targets[i] != work.targets[j]) continue;
      if (!file.seek(HEADER_BYTES + j * sizeof(Entry)) || file.read(&work.other, sizeof(Entry)) != sizeof(Entry) ||
          !file.seek(HEADER_BYTES + (i + 1) * sizeof(Entry)))
        return ReadStatus::Error;
      if (row.kind == work.other.kind && !strncmp(row.target, work.other.target, sizeof(row.target)))
        return ReadStatus::Invalid;
    }
    if (row.kind == Kind::Web) result.archived = true;
    if (result.listing) {
      auto& summary = result.listing->rows[i];
      summary.kind = row.kind;
      memcpy(summary.title, row.title, sizeof(summary.title));
      shorten(summary.hint, sizeof(summary.hint), row.target);
    }
    if (result.selected && result.index == i) *result.selected = row;
    if (result.target && result.kind == row.kind && !strcmp(result.target, row.target)) result.found = i;
  }
  const uint32_t expected =
      uint32_t(header[12]) | (uint32_t(header[13]) << 8) | (uint32_t(header[14]) << 16) | (uint32_t(header[15]) << 24);
  if (checksum != expected) return ReadStatus::Invalid;
  result.count = count;
  result.checksum = checksum;
  result.source = path;
  return ReadStatus::Valid;
}

bool current(Workspace& work, Scan& result) {
  const auto primary = scan(PATH, work, result);
  if (primary == ReadStatus::Valid) return true;
  // An I/O failure must not make an older backup look like a new current generation.
  if (primary == ReadStatus::Error) return false;
  const auto backup = scan(BACKUP, work, result);
  return backup == ReadStatus::Valid || (primary == ReadStatus::Missing && backup == ReadStatus::Missing);
}

bool writeChanges(Workspace& work, const Scan& original, const Entry* added) {
  auto stale = Storage.open(TEMP);
  if (stale && (stale.isDirectory() || !stale.close())) return false;
  HalFile input;
  uint8_t header[HEADER_BYTES]{};
  uint32_t sourceHash = 0;
  if (original.source) {
    input = Storage.open(original.source);
    if (!input || input.isDirectory() || input.size() != HEADER_BYTES + original.count * sizeof(Entry) ||
        input.read(header, sizeof(header)) != sizeof(header))
      return false;
    sourceHash = hashBytes(HASH_SEED, header, 12);
  }
  HalFile file;
  if (!Storage.openFileForWrite("SAVED", TEMP, file)) return false;
  memcpy(header, MAGIC, sizeof(MAGIC));
  header[8] = static_cast<uint8_t>(added ? original.count + 1 : original.count - 1);
  uint32_t hash = hashBytes(HASH_SEED, header, 12);
  bool ok = file.write(header, sizeof(header)) == sizeof(header);
  for (unsigned i = 0; ok && i < original.count; ++i) {
    if (input.read(&work.row, sizeof(Entry)) != sizeof(Entry)) {
      ok = false;
      break;
    }
    sourceHash = hashBytes(sourceHash, &work.row, sizeof(Entry));
    if (static_cast<int>(i) == original.found) continue;
    hash = hashBytes(hash, &work.row, sizeof(Entry));
    ok = file.write(&work.row, sizeof(Entry)) == sizeof(Entry);
  }
  if (input) ok = input.close() && ok && sourceHash == original.checksum;
  if (ok && added) {
    hash = hashBytes(hash, added, sizeof(Entry));
    ok = file.write(added, sizeof(Entry)) == sizeof(Entry);
  }
  for (unsigned i = 0; i < 4; ++i) header[12 + i] = static_cast<uint8_t>(hash >> (8 * i));
  ok = ok && file.seek(0) && file.write(header, sizeof(header)) == sizeof(header);
  ok = file.close() && ok;
  Scan verified;
  ok = ok && scan(TEMP, work, verified) == ReadStatus::Valid && verified.checksum == hash &&
       publishRecoverableFile(TEMP, PATH, original.source == PATH);
  if (!ok) Storage.remove(TEMP);
  return ok;
}
}  // namespace

bool hasArchivedAddresses() {
  auto work = allocateWorkspace();
  Scan result;
  return work && current(*work, result) && result.archived;
}

bool load(Listing& listing) {
  listing.count = 0;
  listing.checksum = 0;
  auto work = allocateWorkspace();
  Scan result;
  result.listing = &listing;
  if (!work || !current(*work, result)) return false;
  listing.count = result.count;
  listing.checksum = result.checksum;
  return true;
}

bool resolve(const Listing& listing, unsigned index, Entry& output) {
  if (index >= listing.count || index >= CAPACITY) return false;
  auto work = allocateWorkspace();
  Scan result;
  result.selected = &output;
  result.index = index;
  return work && current(*work, result) && result.count == listing.count && result.checksum == listing.checksum &&
         listing.rows[index].kind == output.kind;
}

PinState state(Kind kind, const char* target) {
  if (!target || !*target) return PinState::Unavailable;
  auto work = allocateWorkspace();
  Scan result;
  result.kind = kind;
  result.target = target;
  if (!work || !current(*work, result)) return PinState::Unavailable;
  return result.found >= 0 ? PinState::Pinned : PinState::Unpinned;
}

Result pin(Kind kind, const char* title, const char* target) {
  if (!title || !target || !*target || strlen(target) > 1024) return Result::Invalid;
  auto work = allocateWorkspace();
  if (!work) return Result::NoMemory;
  Scan original;
  original.target = target;
  original.kind = kind;
  if (!current(*work, original)) return Result::StorageError;
  if (original.found >= 0) return Result::Saved;
  if (original.count == CAPACITY) return Result::Full;
  auto& row = work->other;
  memset(row.title, 0, sizeof(row.title));
  memset(row.target, 0, sizeof(row.target));
  row.kind = kind;
  shorten(row.title, sizeof(row.title), *title ? title : target);
  memcpy(row.target, target, strlen(target) + 1);
  if (!validEntry(row)) return Result::Invalid;
  return writeChanges(*work, original, &row) ? Result::Saved : Result::StorageError;
}

Result unpin(Kind kind, const char* target) {
  if (!target || !*target) return Result::Invalid;
  auto work = allocateWorkspace();
  if (!work) return Result::NoMemory;
  Scan original;
  original.target = target;
  original.kind = kind;
  if (!current(*work, original)) return Result::StorageError;
  if (original.found < 0) return Result::Invalid;
  return writeChanges(*work, original, nullptr) ? Result::Removed : Result::StorageError;
}
}  // namespace crossloop::saved
