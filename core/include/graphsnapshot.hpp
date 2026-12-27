#ifndef RAVEL_CORE_INCLUDE_GRAPHSNAPSHOT_HPP_
#define RAVEL_CORE_INCLUDE_GRAPHSNAPSHOT_HPP_

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace ravel {

using NodeId = std::uint64_t;
using RelationId = std::uint64_t;

struct Node {
  bool operator==(const Node&) const = default;

  NodeId id = 0;
  std::string title;
  std::string type;
  std::string description{};  // NOLINT(readability-redundant-member-init): GCC warning parity.
  double size = 1;
};

struct Relation {
  bool operator==(const Relation&) const = default;

  RelationId id = 0;
  NodeId from = 0;
  NodeId to = 0;
  std::string type;
  std::string description{};  // NOLINT(readability-redundant-member-init): GCC warning parity.
};

struct Position {
  double x_;
  double y_;

  bool operator==(const Position&) const = default;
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

  std::vector<Node> nodes;
  std::vector<Relation> relations;
  std::vector<std::optional<Position>> positions;

  NodeId next_id_node = 0;
  RelationId next_id_relation = 0;
};

}  // namespace ravel

#endif  // RAVEL_CORE_INCLUDE_GRAPHSNAPSHOT_HPP_
