#ifndef RAVEL_APP_INCLUDE_DOCUMENT_STORE_HPP_
#define RAVEL_APP_INCLUDE_DOCUMENT_STORE_HPP_

#include "storage.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>

namespace ravel::app {

/// Transport-level failure of a document store; domain validation stays in Controller.
enum class StoreError : std::uint8_t {
  NotFound,    ///< Path cannot be opened as a readable file.
  LoadFailed,  ///< File reading or JSON format decoding failed.
  SaveFailed,  ///< Temp write, close, cleanup or atomic rename failed.
};

/// Path-level document port owned by App: transports FileDoc without domain checks.
class IDocumentStore {
 public:
  IDocumentStore() = default;
  IDocumentStore(const IDocumentStore&) = delete;
  IDocumentStore& operator=(const IDocumentStore&) = delete;
  IDocumentStore(IDocumentStore&&) = delete;
  IDocumentStore& operator=(IDocumentStore&&) = delete;
  virtual ~IDocumentStore() = default;

  /// Loads and decodes FileDoc from @p path.
  virtual std::expected<ravel::storage::FileDoc, StoreError> Load(
      const std::filesystem::path& path) = 0;
  /// Publishes @p doc to @p path atomically, leaving no partial target on failure.
  virtual std::expected<void, StoreError> SaveAtomic(const std::filesystem::path& path,
                                                     const ravel::storage::FileDoc& doc) = 0;
};

/// Disk-backed IDocumentStore over JsonStorage (sibling ".tmp" file + rename).
class JsonFileDocumentStore final : public IDocumentStore {
 public:
  std::expected<ravel::storage::FileDoc, StoreError> Load(
      const std::filesystem::path& path) override;
  std::expected<void, StoreError> SaveAtomic(const std::filesystem::path& path,
                                             const ravel::storage::FileDoc& doc) override;
};

}  // namespace ravel::app

#endif  // RAVEL_APP_INCLUDE_DOCUMENT_STORE_HPP_
