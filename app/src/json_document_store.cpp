#include "document_store.hpp"

#include <fstream>
#include <system_error>
#include <utility>

namespace ravel::app {

std::expected<ravel::storage::FileDoc, StoreError> JsonFileDocumentStore::Load(
    const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return std::unexpected(StoreError::NotFound);
  }

  auto loaded = ravel::storage::JsonStorage::Load(file);
  if (!loaded) {
    return std::unexpected(StoreError::LoadFailed);
  }
  return std::move(*loaded);
}

std::expected<void, StoreError> JsonFileDocumentStore::SaveAtomic(
    const std::filesystem::path& path, const ravel::storage::FileDoc& doc) {
  std::filesystem::path temp = path;
  temp += ".tmp";

  auto remove_temp = [&temp]() {
    std::error_code ec;
    std::filesystem::remove(temp, ec);
  };

  std::ofstream file(temp, std::ios::binary);
  if (!file) {
    return std::unexpected(StoreError::SaveFailed);
  }

  // Format/UTF-8 failures arrive via expected; bad_alloc is not swallowed.
  const bool saved = ravel::storage::JsonStorage::Save(doc, file).has_value() && file.good();
  file.close();
  if (!saved || file.fail()) {
    remove_temp();
    return std::unexpected(StoreError::SaveFailed);
  }

  // Temp beside target keeps rename on one filesystem.
  std::error_code ec;
  std::filesystem::rename(temp, path, ec);
  if (ec) {
    remove_temp();
    return std::unexpected(StoreError::SaveFailed);
  }
  return {};
}

}  // namespace ravel::app
