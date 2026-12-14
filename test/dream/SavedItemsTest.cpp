#include <HalStorage.h>

#include <cassert>
#include <cstdio>
#include <cstring>

#include "util/SavedItems.h"

namespace saved = crossloop::saved;
using saved::Kind;
using saved::PinState;
using saved::Result;
constexpr char path[] = "/.crosspoint/crossloop-saved.bin";
constexpr char backup[] = "/.crosspoint/crossloop-saved.bin.bak";
constexpr char part[] = "/.crosspoint/crossloop-saved.bin.part";

// Build existing CLSAVE1 bytes independently from the new streaming writer.
std::vector<uint8_t> original(std::initializer_list<saved::Entry> rows) {
  static_assert(sizeof(saved::Entry) == 1123);
  std::vector<uint8_t> bytes{'C', 'L', 'S', 'A', 'V', 'E', '1', 0, static_cast<uint8_t>(rows.size())};
  bytes.resize(16);
  for (const auto& row : rows) {
    const auto* data = reinterpret_cast<const uint8_t*>(&row);
    bytes.insert(bytes.end(), data, data + sizeof(row));
  }
  unsigned hash = 2166136261u;
  for (size_t i = 0; i < bytes.size(); ++i)
    if (i < 12 || i >= 16) hash = (hash ^ bytes[i]) * 16777619u;
  for (unsigned i = 0; i < 4; ++i) bytes[12 + i] = static_cast<uint8_t>(hash >> (i * 8));
  return bytes;
}

int main() {
  static_assert(sizeof(saved::Listing) < 6000);
  fake::reset();
  saved::Listing listing;
  saved::Entry entry;
  assert(saved::load(listing) && listing.count == 0);
  assert(!saved::hasArchivedAddresses());
  assert(!saved::resolve(listing, 0, entry));
  const saved::Entry book{Kind::Book, "First", "/Books/first.epub"};
  const saved::Entry archived{Kind::Web, "Old", "https://example.com/kept"};
  const auto mixed = original({archived, book});
  fake::add(path, "");
  fake::files.at(path)->bytes = mixed;
  assert(saved::hasArchivedAddresses());
  assert(saved::load(listing) && listing.count == 2);
  assert(saved::resolve(listing, 0, entry) && !strcmp(entry.target, archived.target));
  assert(saved::state(Kind::Book, book.target) == PinState::Pinned);
  assert(saved::pin(Kind::Book, "Renamed", book.target) == Result::Saved);
  assert(fake::files.at(path)->bytes == mixed);  // A repeated pin must not toggle or overwrite.
  assert(saved::unpin(Kind::Web, archived.target) == Result::Removed);
  assert(!saved::hasArchivedAddresses());
  assert(fake::files.at(path)->bytes == original({book}) && fake::files.at(backup)->bytes == mixed);
  assert(!saved::resolve(listing, 0, entry));  // Stale selection must not open a different row.
  assert(saved::unpin(Kind::Web, archived.target) == Result::Invalid);
  assert(saved::pin(Kind::Web, "Bad", "file:///private") == Result::Invalid);
  assert(saved::pin(Kind::Book, "Bad", "/Books/../private") == Result::Invalid);
  assert(saved::pin(Kind::Book, "\xc0\x80", "/bad.epub") == Result::Invalid);
  assert(saved::pin(Kind::Book, "\xed\xa0\x80", "/bad.epub") == Result::Invalid);
  assert(saved::pin(Kind::Book, "Line\nbreak", "/bad.epub") == Result::Invalid);
  const auto title = std::string(95, 'a') + "\xc3\xa9";
  const auto longPath = "/" + std::string(1023, 'x');
  assert(saved::pin(Kind::Book, title.c_str(), longPath.c_str()) == Result::Saved);
  assert(saved::load(listing) && listing.count == 2);
  assert(saved::resolve(listing, 1, entry) && strlen(entry.title) == 95 && entry.target == longPath);
  assert(strlen(listing.rows[1].hint) < sizeof(listing.rows[1].hint));
  assert(saved::pin(Kind::Book, "Bad", (longPath + "x").c_str()) == Result::Invalid);
  const auto stable = fake::files.at(path)->bytes;
  for (int fault = 0; fault < 9; ++fault) {
    fake::files.at(path)->bytes = stable;
    if (fault == 0) fake::failWrite = 0;
    if (fault == 1) fake::shortWrite = 7;
    if (fault == 2) fake::failClosePath = part;
    if (fault == 3) fake::failRename = 0;
    if (fault == 4) fake::failRename = 1;
    if (fault == 5) fake::failAlloc = 0;
    if (fault == 6) fake::failRead = 0;
    if (fault == 7) fake::failRead = 4;   // Read while copying the validated rows.
    if (fault == 8) fake::failWrite = 4;  // Final checksum header.
    const auto outcome = saved::pin(Kind::Book, "New", "/new.epub");
    assert(outcome == (fault == 5 ? Result::NoMemory : Result::StorageError));
    assert(saved::load(listing) && listing.count == 2);
    assert(fake::files.at(path)->bytes == stable);
  }
  fake::add(backup, "");
  fake::files.at(backup)->bytes = mixed;
  fake::files.at(path)->bytes[20] ^= 1;
  assert(saved::load(listing) && listing.count == 2 && listing.rows[0].kind == Kind::Web);
  assert(saved::unpin(Kind::Book, book.target) == Result::Removed);
  assert(fake::files.at(path)->bytes == original({archived}) && fake::files.at(backup)->bytes == mixed);
  fake::files.at(path)->bytes = original({book, book});  // Valid checksum, duplicate logical entry.
  fake::files.at(backup)->bytes[0] = 'Y';
  const auto broken = fake::files.at(path)->bytes;
  assert(!saved::load(listing) && listing.count == 0);
  assert(saved::state(Kind::Book, book.target) == PinState::Unavailable);
  assert(saved::pin(Kind::Book, "New", "/new.epub") == Result::StorageError);
  assert(fake::files.at(path)->bytes == broken);
  fake::reset();
  assert(saved::pin(Kind::Book, "Book", "/book.epub") == Result::Saved);
  assert(saved::unpin(Kind::Book, "/book.epub") == Result::Removed);
  assert(saved::load(listing) && listing.count == 0 && fake::files.at(path)->bytes == original({}));
  for (unsigned i = 0; i < saved::CAPACITY; ++i) {
    const auto url = "https://example.com/" + std::to_string(i);
    assert(saved::pin(Kind::Web, "Archive", url.c_str()) == Result::Saved);
  }
  assert(saved::load(listing) && listing.count == saved::CAPACITY);
  assert(saved::pin(Kind::Book, "Extra", "/extra.epub") == Result::Full);
  assert(saved::unpin(Kind::Web, "https://example.com/31") == Result::Removed);
  assert(saved::pin(Kind::Book, "Extra", "/extra.epub") == Result::Saved);
  assert(saved::load(listing) && saved::resolve(listing, 31, entry) && !strcmp(entry.target, "/extra.epub"));
  fake::add(part);
  fake::files.at(part)->directory = true;
  assert(saved::unpin(Kind::Book, "/extra.epub") == Result::StorageError && fake::files.at(part)->directory);
  std::puts("Saved items: CLSAVE1 migration, offline references, recovery, bounds, UTF-8 and fault checks passed");
}
