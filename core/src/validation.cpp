#include "graph.hpp"

#include <format>

namespace ravel {

void ValidateSnapshotCounters(const GraphSnapshot& src, std::uint64_t max_entities) {
  if (!IsValidCounter(src.next_id_node, max_entities)) {
    throw std::runtime_error(
        std::format("Graph::FromSnapshot next_id_node > limit = {}", max_entities));
  }
  if (!IsValidCounter(src.next_id_relation, max_entities)) {
    throw std::runtime_error(
        std::format("Graph::FromSnapshot next_id_relation > limit = {}", max_entities));
  }
}

void ValidateSnapshotStructure(const GraphSnapshot& src) {
  if (src.next_id_node == 0 &&
      (!src.nodes.empty() || src.next_id_relation != 0 || !src.relations.empty())) {
    throw std::runtime_error("Graph::FromSnapshot Graph with next_id_node = 0 has nodes/relations");
  }
  if (src.next_id_relation == 0 && !src.relations.empty()) {
    throw std::runtime_error("Graph::FromSnapshot Graph with next_id_relation = 0 has relations");
  }
  if (src.nodes.size() != src.positions.size()) {
    throw std::runtime_error("Graph::FromSnapshot positions size != nodes size");
  }
}

LiveNodeIds ValidateSnapshotNodes(const GraphSnapshot& src) {
  LiveNodeIds alive_nodes;
  for (const Node& node : src.nodes) {
    if (!src.ontology_node.contains(node.type)) {
      throw std::runtime_error("Graph::FromSnapshot node with non-existent type");
    }
    if (!alive_nodes.insert(node.id).second) {
      throw std::runtime_error("Graph::FromSnapshot node with repeated id");
    }
    if (node.id >= src.next_id_node) {
      throw std::runtime_error("Graph::FromSnapshot node with id >= next_id");
    }
    if (!IsValidSize(node.size)) {
      throw std::runtime_error("Graph::FromSnapshot node with non-positive/nan/inf size");
    }
  }
  return alive_nodes;
}

void ValidateSnapshotRelations(const GraphSnapshot& src, const LiveNodeIds& alive_nodes) {
  std::unordered_set<RelationId> alive_relations;
  for (const Relation& relation : src.relations) {
    if (!src.ontology_relation.contains(relation.type)) {
      throw std::runtime_error("Graph::FromSnapshot relation with non-existent type");
    }
    if (!alive_nodes.contains(relation.from)) {
      throw std::runtime_error("Graph::FromSnapshot relation with non-existent from");
    }
    if (!alive_nodes.contains(relation.to)) {
      throw std::runtime_error("Graph::FromSnapshot relation with non-existent to");
    }
    if (!alive_relations.insert(relation.id).second) {
      throw std::runtime_error("Graph::FromSnapshot relation with repeated id");
    }
    if (relation.id >= src.next_id_relation) {
      throw std::runtime_error("Graph::FromSnapshot relation with id >= next_id");
    }
  }
}

void ValidateSnapshotPositions(const GraphSnapshot& src) {
  for (const std::optional<Position>& pos : src.positions) {
    if (pos != std::nullopt && (!std::isfinite(pos->x_) || !std::isfinite(pos->y_))) {
      throw std::runtime_error("Graph::FromSnapshot node with nan/inf position");
    }
  }
}

}  // namespace ravel
