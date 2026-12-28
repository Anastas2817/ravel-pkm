#ifndef RAVEL_STORAGE_INCLUDE_STORAGE_HPP_
#define RAVEL_STORAGE_INCLUDE_STORAGE_HPP_

#include "graphsnapshot.hpp"

#include <cstdint>
#include <istream>
#include <ostream>
#include <string>
#include <vector>

namespace ravel::storage {

/// Full persisted document: graph snapshot plus user-approved cycle hints (relation-id paths).
struct FileDoc {
  GraphSnapshot snapshot;
  std::vector<std::vector<RelationId>> allowed_cycles;
};

/// JSON reader/writer for FileDoc (format_version = 4).
class JsonStorage {
 public:
  /// Serializes as 2-space-indented JSON (omits default description and size).
  /// @throws std::runtime_error on stream failure or serialization error (e.g. invalid UTF-8).
  static void Save(const FileDoc& f, std::ostream& out);

  /// Validates JSON syntax, field types, format_version and known keys (incl. no legacy
  /// positions/next_id_*); cross-entity invariants are left to Graph::FromSnapshot.
  /// @throws std::runtime_error on malformed JSON, unknown keys, repeated type names, stream
  /// errors or wrong format_version.
  static FileDoc Load(std::istream& in);

  /// Current on-disk schema version.
  static constexpr std::uint64_t kFormatVersion = 4;
};

}  // namespace ravel::storage

#endif  // RAVEL_STORAGE_INCLUDE_STORAGE_HPP_
