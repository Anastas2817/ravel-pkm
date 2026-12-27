#ifndef RAVEL_STORAGE_INCLUDE_STORAGE_HPP_
#define RAVEL_STORAGE_INCLUDE_STORAGE_HPP_

#include "graphsnapshot.hpp"

#include <cstdint>
#include <istream>
#include <ostream>
#include <string>
#include <vector>

namespace ravel::storage {

struct FileDoc {
  GraphSnapshot snapshot;
  std::vector<std::vector<RelationId>> allowed_cycles;
};

class JsonStorage {
 public:
  // Syntax, JSON types and known keys only; cross-entity graph semantics are
  // left to Graph::FromSnapshot. Unknown keys (incl. legacy positions/next_id_*)
  // and duplicate ontology names are rejected.
  /// @throws std::runtime_error on invalid JSON, unknown keys or I/O failure.
  static void Save(const FileDoc& f, std::ostream& out);
  /// @throws std::runtime_error on malformed input, unknown keys or wrong format_version.
  static FileDoc Load(std::istream& in);
  static constexpr std::uint64_t kFormatVersion = 4;
};

}  // namespace ravel::storage

#endif  // RAVEL_STORAGE_INCLUDE_STORAGE_HPP_
