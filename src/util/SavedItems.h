#pragma once

#include <cstddef>
#include <cstdint>

namespace crossloop::saved {
constexpr size_t CAPACITY = 32;
enum class Kind : uint8_t { Book = 1, Web = 2 };

// The CLSAVE1 disk format is shared by pins and legacy addresses.
struct Entry {
  Kind kind{};
  char title[97]{};
  char target[1025]{};
};
struct Summary {
  Kind kind{};
  char title[97]{};
  char hint[81]{};
};
struct Listing {
  Summary rows[CAPACITY]{};
  uint32_t checksum = 0;
  unsigned count = 0;
};

enum class PinState { Pinned, Unpinned, Unavailable };
enum class Result { Saved, Removed, Full, Invalid, StorageError, NoMemory };
bool load(Listing& listing);
bool hasArchivedAddresses();
bool resolve(const Listing& listing, unsigned index, Entry& output);
PinState state(Kind kind, const char* target);
Result pin(Kind kind, const char* title, const char* target);
Result unpin(Kind kind, const char* target);
}  // namespace crossloop::saved
