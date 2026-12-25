#ifndef RAVEL_CORE_INCLUDE_VALIDATION_HPP_
#define RAVEL_CORE_INCLUDE_VALIDATION_HPP_

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ravel {

using NodeId = std::uint64_t;
using RelationId = std::uint64_t;

[[nodiscard]] constexpr bool IsHexDigit(char c) noexcept {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
[[nodiscard]] constexpr bool IsValidHexColor(std::string_view color) noexcept {
  return color.size() == 7 && color[0] == '#' &&
         std::all_of(color.begin() + 1, color.end(), IsHexDigit);
}

[[nodiscard]] constexpr bool IsValidArrow(std::string_view arrow) {
  return (arrow == "solid" || arrow == "dashed" || arrow == "dotted");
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

class Node;
class Relation;
class RelationType;
struct Position;

struct NodeTypeSnapshot {
  bool operator==(const NodeTypeSnapshot&) const = default;

  std::string color = "#000000";
  std::string shape = "rect";
  std::string frame_color = "#000000";
};

using NodeTypeSnapshots = std::map<std::string, NodeTypeSnapshot>;

struct GraphSnapshot {
  NodeTypeSnapshots ontology_node;
  std::map<std::string, RelationType> ontology_relation;

  std::vector<Node> nodes;
  std::vector<Relation> relations;
  std::vector<std::optional<Position>> positions;

  NodeId next_id_node = 0;
  RelationId next_id_relation = 0;
};

}  // namespace ravel

#endif  // RAVEL_CORE_INCLUDE_VALIDATION_HPP_
