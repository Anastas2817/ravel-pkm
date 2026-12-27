#ifndef RAVEL_CORE_INCLUDE_GRAPHSNAPSHOT_HPP_
#define RAVEL_CORE_INCLUDE_GRAPHSNAPSHOT_HPP_

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ravel {

using NodeId = std::uint64_t;
using RelationId = std::uint64_t;

struct Position {
  double x = 0.0;
  double y = 0.0;

  bool operator==(const Position&) const = default;
};

struct NodeSnapshot {
  bool operator==(const NodeSnapshot&) const = default;

  NodeId id = 0;
  std::string title;
  std::string type;
  std::string description{};  // NOLINT(readability-redundant-member-init): GCC warning parity.
  double size = 1;
  Position position{0.0, 0.0};
};

struct RelationSnapshot {
  bool operator==(const RelationSnapshot&) const = default;

  RelationId id = 0;
  NodeId from = 0;
  NodeId to = 0;
  std::string type;
  std::string description{};  // NOLINT(readability-redundant-member-init): GCC warning parity.
};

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

  std::vector<NodeSnapshot> nodes;
  std::vector<RelationSnapshot> relations;
};

}  // namespace ravel

#endif  // RAVEL_CORE_INCLUDE_GRAPHSNAPSHOT_HPP_
