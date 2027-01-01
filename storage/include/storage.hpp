#ifndef RAVEL_STORAGE_INCLUDE_STORAGE_HPP_
#define RAVEL_STORAGE_INCLUDE_STORAGE_HPP_

#include "graphsnapshot.hpp"

#include <cstdint>
#include <expected>
#include <istream>
#include <ostream>
#include <string>
#include <variant>
#include <vector>

namespace ravel::storage {

/// Full persisted document: graph snapshot plus user-approved cycle hints (relation-id paths).
struct FileDoc {
  GraphSnapshot snapshot;
  std::vector<std::vector<RelationId>> allowed_cycles;
};

enum class StorageErrorCode : std::uint8_t {
  NonObject,
  UnknownKey,
  NonArray,
  WrongFieldType,
  MissingKey,
  InvalidFormatVersion,
  RepeatedTypeName,
  ParseError,
  OutputFailed,
  InvalidUTF8,
  InputFailed,
};

/// Positional structured argument for UI messages (see StorageErrorCode layouts).
using StorageErrorArg = std::variant<std::uint64_t, std::string>;

/// Format/schema error; context is a debug detail, args feeds localized formatting.
/// args by code: NonObject/UnknownKey/NonArray/RepeatedTypeName(path, extra), WrongFieldType(path,
/// expected, actual), MissingKey(object_path, key), InvalidFormatVersion(expected_version,
/// actual_text), ParseError(detail), OutputFailed/InvalidUTF8/InputFailed().
struct StorageError {
  StorageErrorCode code;
  std::string context;
  std::vector<StorageErrorArg> args;
};

using LoadResult = std::expected<FileDoc, std::vector<StorageError>>;
using SaveResult = std::expected<void, StorageError>;

/// JSON reader/writer for FileDoc (format_version = 4).
class JsonStorage {
 public:
  /// Serializes as 2-space-indented JSON (omits default description and size).
  /// Returns SaveResult with OutputFailed or InvalidUTF8 on failure.
  static SaveResult Save(const FileDoc& f, std::ostream& out);

  /// Validates JSON syntax, field types, format_version and known keys (incl. no legacy
  /// positions/next_id_*); cross-entity invariants are left to Graph::FromSnapshot.
  /// Collects validation errors across sections; fatal stream/parse errors return one error.
  static LoadResult Load(std::istream& in);

  /// Current on-disk schema version.
  static constexpr std::uint64_t kFormatVersion = 4;
};

}  // namespace ravel::storage

#endif  // RAVEL_STORAGE_INCLUDE_STORAGE_HPP_
