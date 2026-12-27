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
  // Syntax and structure only; graph semantics are not validated here
  // (that is Graph::FromSnapshot's job on Load).
  static void Save(const FileDoc& f, std::ostream& out);
  static FileDoc Load(std::istream& in);
  static constexpr std::uint64_t kFormatVersion = 3;
};

}  // namespace ravel::storage

#endif  // RAVEL_STORAGE_INCLUDE_STORAGE_HPP_
