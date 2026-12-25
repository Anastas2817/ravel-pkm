#ifndef RAVEL_CORE_INCLUDE_VALIDATION_HPP_
#define RAVEL_CORE_INCLUDE_VALIDATION_HPP_

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace ravel {

/// Invalid input rejected by Graph or Ontology operations.
class DomainError : public std::invalid_argument {
 public:
  using std::invalid_argument::invalid_argument;
};

using NodeId = std::uint64_t;
using RelationId = std::uint64_t;

[[nodiscard]] constexpr bool IsHexDigit(char c) noexcept {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
[[nodiscard]] constexpr bool IsValidHexColor(std::string_view color) noexcept {
  return color.size() == 7 && color[0] == '#' &&
         std::all_of(color.begin() + 1, color.end(), IsHexDigit);
}

[[nodiscard]] inline bool IsValidSize(double size) {
  return size > 0 && std::isfinite(size);
}

[[nodiscard]] inline bool IsValidPosition(double x, double y) {
  return std::isfinite(x) && std::isfinite(y);
}

[[nodiscard]] constexpr bool IsValidCounter(std::uint64_t id, std::uint64_t mx) {
  return id <= mx;
}

struct Node;
struct Relation;
struct Position;

struct NodeTypeSnapshot {
  bool operator==(const NodeTypeSnapshot&) const = default;

  std::string color = "#000000";
  std::string shape = "rect";
  std::string frame_color = "#000000";
};

using NodeTypeSnapshots = std::map<std::string, NodeTypeSnapshot>;

struct RelationTypeSnapshot {
  bool operator==(const RelationTypeSnapshot&) const = default;

  std::string color = "#000000";
  std::string arrow = "solid";
  bool symmetric = false;
  bool transitive = false;
};

using RelationTypeSnapshots = std::map<std::string, RelationTypeSnapshot>;

struct GraphSnapshot {
  NodeTypeSnapshots ontology_node;
  RelationTypeSnapshots ontology_relation;

  std::vector<Node> nodes;
  std::vector<Relation> relations;
  std::vector<std::optional<Position>> positions;

  NodeId next_id_node = 0;
  RelationId next_id_relation = 0;
};

using LiveNodeIds = std::unordered_set<NodeId>;

/// Validate snapshot invariants; throw std::runtime_error on the first violation.
void ValidateSnapshotCounters(const GraphSnapshot& src, std::uint64_t max_entities);
void ValidateSnapshotStructure(const GraphSnapshot& src);
LiveNodeIds ValidateSnapshotNodes(const GraphSnapshot& src);
void ValidateSnapshotRelations(const GraphSnapshot& src, const LiveNodeIds& alive_nodes);
void ValidateSnapshotPositions(const GraphSnapshot& src);

}  // namespace ravel

#endif  // RAVEL_CORE_INCLUDE_VALIDATION_HPP_
