#include "document_store.hpp"

#include <cerrno>
#include <fstream>
#include <system_error>
#include <utility>

namespace ravel::app {
namespace {

StoreError OpenFailureKind(const std::filesystem::path& path, int open_errno) {
  if (open_errno == EACCES || open_errno == EPERM) {
    return StoreError::PermissionDenied;
  }
  std::error_code ec;
  const bool exists = std::filesystem::exists(path, ec);
  if (ec == std::errc::permission_denied) {
    return StoreError::PermissionDenied;
  }
  if (!exists && !ec) {
    return StoreError::NotFound;
  }
  return StoreError::LoadFailed;
}

}  // namespace

std::expected<ravel::storage::FileDoc, StoreErrorInfo> JsonFileDocumentStore::Load(
    const std::filesystem::path& path) {
  errno = 0;
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return std::unexpected(
        StoreErrorInfo{OpenFailureKind(path, errno), std::vector<ravel::storage::StorageError>{}});
  }

  auto loaded = ravel::storage::JsonStorage::Load(file);
  if (!loaded) {
    return std::unexpected(StoreErrorInfo{StoreError::LoadFailed, std::move(loaded).error()});
  }
  return std::move(*loaded);
}

std::expected<void, StoreErrorInfo> JsonFileDocumentStore::SaveAtomic(
    const std::filesystem::path& path, const ravel::storage::FileDoc& doc) {
  std::filesystem::path temp = path;
  temp += ".tmp";

  auto remove_temp = [&temp]() {
    std::error_code ec;
    std::filesystem::remove(temp, ec);
  };

  errno = 0;
  std::ofstream file(temp, std::ios::binary);
  if (!file) {
    const StoreError kind =
        (errno == EACCES || errno == EPERM) ? StoreError::PermissionDenied : StoreError::SaveFailed;
    return std::unexpected(StoreErrorInfo{kind, std::vector<ravel::storage::StorageError>{}});
  }

  // Format/UTF-8 failures arrive via expected; bad_alloc is not swallowed.
  auto save_res = ravel::storage::JsonStorage::Save(doc, file);
  const bool saved = save_res.has_value() && file.good();
  file.close();
  if (!saved || file.fail()) {
    remove_temp();
    std::vector<ravel::storage::StorageError> errors;
    if (!save_res.has_value()) {
      errors.push_back(std::move(save_res).error());
    }
    return std::unexpected(StoreErrorInfo{StoreError::SaveFailed, std::move(errors)});
  }

  // Temp beside target keeps rename on one filesystem.
  std::error_code ec;
  std::filesystem::rename(temp, path, ec);
  if (ec) {
    remove_temp();
    return std::unexpected(
        StoreErrorInfo{StoreError::SaveFailed, std::vector<ravel::storage::StorageError>{}});
  }
  return {};
}

}  // namespace ravel::app
