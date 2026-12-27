#include "graph.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <format>
#include <unordered_set>

namespace ravel {

void Graph::AssertSynced() const {
  assert(node_states_.size() == positions_.size());
  assert(node_states_.size() == nodes_.size());
  assert(relation_states_.size() == relations_.size());
}

void Graph::ReserveNode(NodeId needed) {
  AssertSynced();

  const std::size_t capacity = nodes_.capacity();
  if (needed < capacity) {
    return;
  }

  const std::size_t doubled = std::max(needed, capacity * 2);

  node_states_.reserve(doubled);
  positions_.reserve(doubled);
  nodes_.reserve(doubled);
}

void Graph::ReserveRelation(RelationId needed) {
  AssertSynced();

  const std::size_t capacity = relations_.capacity();

  if (needed < capacity) {
    return;
  }

  const std::size_t doubled = std::max(needed, capacity * 2);

  relation_states_.reserve(doubled);
  relations_.reserve(doubled);
}

void Graph::ReserveAccess(NodeId from, NodeId to) {
  std::map<NodeId, std::vector<RelationId>> prepared;
  const auto prepare = [this, &prepared](NodeId id) {
    const auto current = access_.find(id);
    if (current != access_.end() && current->second.size() < current->second.capacity()) {
      return;
    }
    const auto target = prepared.try_emplace(id).first;
    if (current != access_.end()) {
      target->second = current->second;
    }
    const std::size_t capacity = target->second.capacity();
    target->second.reserve(capacity != 0 ? capacity * 2 : 1);
  };
  prepare(from);
  if (to != from) {
    prepare(to);
  }

  const auto commit = [this, &prepared](NodeId id) {
    const auto source = prepared.find(id);
    if (source == prepared.end()) {
      return;
    }
    const auto target = access_.find(id);
    if (target == access_.end()) {
      access_.insert(prepared.extract(source));
    } else {
      target->second.swap(source->second);
    }
  };
  commit(from);
  if (to != from) {
    commit(to);
  }
}

namespace {

[[nodiscard]] inline bool IsPositiveFinite(double size) {
  return size > 0 && std::isfinite(size);
}

}  // namespace

NodeId Graph::AddNode(std::string title, std::string type, std::string description, double size) {
  // validate
  if (!ontology_.HasNodeType(type)) {
    throw DomainError("Graph::AddNode non-existent type");
  }
  if (!IsPositiveFinite(size)) {
    throw DomainError("Graph::AddNode non-positive size");
  }
  if (next_id_node_ + 1 > kMaxEntities) {
    throw DomainError(std::format("Graph::AddNode id > {}", kMaxEntities));
  }
  ReserveNode(next_id_node_);

  // apply
  const NodeId id = next_id_node_++;
  nodes_.emplace_back(id, std::move(title), std::move(type), std::move(description), size);
  positions_.push_back(std::nullopt);
  node_states_.push_back(LifeState::Alive);
  return id;
}

bool Graph::HasNode(NodeId id) const noexcept {
  return id < next_id_node_ && node_states_[id] == LifeState::Alive;
}

Node Graph::ChangeNode(NodeId id, const std::string& title, const std::string& type,
                       const std::string& description, double size) {
  // validate
  if (!HasNode(id)) {
    throw DomainError("Graph::ChangeNode non-existent Node");
  }
  if (!ontology_.HasNodeType(type)) {
    throw DomainError("Graph::ChangeNode non-existent type");
  }
  if (!IsPositiveFinite(size)) {
    throw DomainError("Graph::ChangeNode non-positive/inf size");
  }

  // apply
  Node src = nodes_[id];
  if (title == src.title && type == src.type && description == src.description &&
      size == src.size) {
    return src;
  }
  nodes_[id] = Node(id, title, type, description, size);
  return src;
}

bool Graph::HasRelation(RelationId id) const noexcept {
  return id < next_id_relation_ && relation_states_[id] == LifeState::Alive;
}

RelationId Graph::AddRelation(NodeId from, NodeId to, std::string type, std::string description) {
  // validate
  if (!ontology_.HasRelationType(type)) {
    throw DomainError("Graph::AddRelation non-existent type");
  }
  if (!HasNode(from)) {
    throw DomainError("Graph::AddRelation non-existent node from");
  }
  if (!HasNode(to)) {
    throw DomainError("Graph::AddRelation non-existent node to");
  }
  if (next_id_relation_ + 1 > kMaxEntities) {
    throw DomainError(std::format("Graph::AddRelation id > {}", kMaxEntities));
  }
  const auto access_it = access_.find(from);
  if (access_it != access_.end()) {
    for (const RelationId id : access_it->second) {
      const Relation& rel = relations_[id];
      if (rel.from == from && rel.to == to && rel.type == type) {
        throw DomainError("Graph::AddRelation relation with same from, to and type already exists");
      }
    }
  }
  ReserveRelation(next_id_relation_);
  ReserveAccess(from, to);

  // apply
  const RelationId id = next_id_relation_++;
  relations_.emplace_back(id, from, to, std::move(type), std::move(description));
  relation_states_.push_back(LifeState::Alive);
  access_[from].push_back(id);
  if (to != from) {
    access_[to].push_back(id);
  }
  return id;
}

Relation Graph::ChangeRelation(RelationId id, const std::string& type,
                               const std::string& description) {
  // validate
  if (!HasRelation(id)) {
    throw DomainError("Graph::ChangeRelation non-existent Relation");
  }
  if (!ontology_.HasRelationType(type)) {
    throw DomainError("Graph::ChangeRelation non-existent type");
  }

  // apply
  Relation src = relations_[id];
  if (type == src.type && description == src.description) {
    return src;
  }
  relations_[id] = Relation(id, src.from, src.to, type, description);
  return src;
}

std::optional<RelationId> Graph::ResolveRelationId(NodeId from, NodeId to,
                                                   const std::string& type) const {
  // validate
  if (!HasNode(from) || !HasNode(to)) {
    throw DomainError("Graph::ResolveRelationId non-existent from/to");
  }
  if (!ontology_.HasRelationType(type)) {
    throw DomainError("Graph::ResolveRelationId non-existent type");
  }

  // apply
  auto it = access_.find(from);
  if (it == access_.end()) {
    return std::nullopt;
  }
  for (const RelationId id : it->second) {
    if (relations_[id].from == from && relations_[id].to == to && relations_[id].type == type) {
      return id;
    }
  }
  return std::nullopt;
}

std::optional<Position> Graph::MoveNode(NodeId id, Position pos) {
  // validate
  if (!HasNode(id) || !std::isfinite(pos.x) || !std::isfinite(pos.y)) {
    throw DomainError("Graph::MoveNode non-existent Node or move to nan/inf");
  }

  // apply
  std::optional<Position> prev_pos = positions_[id];
  positions_[id] = pos;
  return prev_pos;
}

std::vector<RelationId> Graph::Delete(const std::vector<NodeId>& node_ids,
                                      const std::vector<RelationId>& rel_ids) {
  // validate
  std::set<NodeId> unique_n;
  for (const NodeId id : node_ids) {
    if (!HasNode(id)) {
      throw DomainError("Graph::Delete non-existent Node");
    }
    unique_n.insert(id);
  }
  std::set<RelationId> unique_r;
  for (const RelationId id : rel_ids) {
    if (!HasRelation(id)) {
      throw DomainError("Graph::Delete non-existent Relation");
    }
    unique_r.insert(id);
  }

  for (const NodeId id : unique_n) {
    const auto it = access_.find(id);
    if (it != access_.end()) {
      unique_r.insert(it->second.begin(), it->second.end());
    }
  }
  const std::vector<RelationId> result(unique_r.begin(), unique_r.end());

  // apply
  for (const NodeId id : unique_n) {
    access_.erase(id);
    node_states_[id] = LifeState::Restorable;
  }
  EraseRelations(unique_r);
  return result;
}

void Graph::EraseRelations(const std::set<RelationId>& unique_ids) {
  // Deleted endpoints are already absent from access_; guards prevent recreating their entries.
  for (const RelationId id : unique_ids) {
    relation_states_[id] = LifeState::Restorable;
    const NodeId from = relations_[id].from;
    const NodeId to = relations_[id].to;
    if (HasNode(from)) {
      access_[from].erase(std::find(access_[from].begin(), access_[from].end(), id));
    }
    if (to != from && HasNode(to)) {
      access_[to].erase(std::find(access_[to].begin(), access_[to].end(), id));
    }
  }
}

void Graph::Restore(const std::vector<NodeId>& node_ids, const std::vector<RelationId>& rel_ids) {
  // validate
  std::set<NodeId> unique_n;
  for (const NodeId id : node_ids) {
    if (id >= node_states_.size() || node_states_[id] != LifeState::Restorable) {
      throw DomainError("Graph::Restore non-Restorable Node");
    }
    unique_n.insert(id);
  }
  const auto available = [this, &unique_n](NodeId id) {
    return HasNode(id) || unique_n.contains(id);
  };
  std::set<RelationId> unique_r;
  for (const RelationId id : rel_ids) {
    if (id >= relation_states_.size() || relation_states_[id] != LifeState::Restorable) {
      throw DomainError("Graph::Restore non-Restorable Relation");
    }
    if (!available(relations_[id].from) || !available(relations_[id].to)) {
      throw DomainError("Graph::Restore Relation endpoint is not alive");
    }
    unique_r.insert(id);
  }

  // prepare access_ before touching any state so a failed allocation leaves the graph unchanged
  std::set<NodeId> missing_access;
  for (const RelationId id : unique_r) {
    const NodeId from = relations_[id].from;
    const NodeId to = relations_[id].to;
    if (!access_.contains(from)) {
      missing_access.insert(from);
    }
    if (!access_.contains(to)) {
      missing_access.insert(to);
    }
  }
  try {
    for (const RelationId id : unique_r) {
      ReserveAccess(relations_[id].from, relations_[id].to);
    }
  } catch (...) {
    for (const NodeId id : missing_access) {
      access_.erase(id);
    }
    throw;
  }

  // apply (capacity is already reserved, so push_back does not allocate)
  for (const NodeId id : unique_n) {
    node_states_[id] = LifeState::Alive;
  }
  for (const RelationId id : unique_r) {
    relation_states_[id] = LifeState::Alive;
    access_[relations_[id].from].push_back(id);
    if (relations_[id].to != relations_[id].from) {
      access_[relations_[id].to].push_back(id);
    }
  }
}

namespace {

void ValidateSnapshotCounters(const GraphSnapshot& src, std::uint64_t max_entities) {
  if (src.next_id_node > max_entities) {
    throw std::runtime_error(
        std::format("Graph::FromSnapshot next_id_node > limit = {}", max_entities));
  }
  if (src.next_id_relation > max_entities) {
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

using LiveNodeIds = std::unordered_set<NodeId>;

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
    if (!IsPositiveFinite(node.size)) {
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
    if (pos != std::nullopt && (!std::isfinite(pos->x) || !std::isfinite(pos->y))) {
      throw std::runtime_error("Graph::FromSnapshot node with nan/inf position");
    }
  }
}

}  // namespace

Graph Graph::FromSnapshot(const GraphSnapshot& src) {
  // validate
  ValidateSnapshotCounters(src, kMaxEntities);
  if (src.next_id_node == 0 && src.nodes.empty() && src.next_id_relation == 0 &&
      src.relations.empty()) {
    // A types-only snapshot must preserve its ontology.
    Graph g;
    g.ontology_ = Ontology::FromSnapshot(src.ontology_node, src.ontology_relation);
    return g;
  }
  ValidateSnapshotStructure(src);
  const LiveNodeIds alive_nodes = ValidateSnapshotNodes(src);
  ValidateSnapshotRelations(src, alive_nodes);
  ValidateSnapshotPositions(src);

  // apply
  Graph g;
  g.next_id_node_ = src.next_id_node;
  g.next_id_relation_ = src.next_id_relation;

  g.ontology_ = Ontology::FromSnapshot(src.ontology_node, src.ontology_relation);

  // Historical id gaps stay non-restorable (ADR-002).
  g.nodes_ = std::vector<Node>(src.next_id_node, Node(0, "", "", ""));
  g.positions_ = std::vector<std::optional<Position>>(src.next_id_node, std::nullopt);
  g.node_states_ = std::vector<LifeState>(src.next_id_node, LifeState::Dead);
  for (std::size_t i = 0; i < src.nodes.size(); ++i) {
    const Node& node = src.nodes[i];
    g.nodes_[node.id] = node;
    g.positions_[node.id] = src.positions[i];
    g.node_states_[node.id] = LifeState::Alive;
  }
  // Historical id gaps stay non-restorable (ADR-002).
  g.relations_ = std::vector<Relation>(src.next_id_relation, Relation(0, 0, 0, "", ""));
  g.relation_states_ = std::vector<LifeState>(src.next_id_relation, LifeState::Dead);
  for (const Relation& relation : src.relations) {
    g.relations_[relation.id] = relation;
    g.relation_states_[relation.id] = LifeState::Alive;
    g.access_[relation.from].push_back(relation.id);
    if (relation.to != relation.from) {
      g.access_[relation.to].push_back(relation.id);
    }
  }

  return g;
}

GraphSnapshot Graph::ToSnapshot() const {
  GraphSnapshot dest;
  dest.next_id_node = next_id_node_;
  dest.next_id_relation = next_id_relation_;
  for (const auto& [name, type] : ontology_.ontology_node()) {
    dest.ontology_node.try_emplace(
        name, NodeTypeSnapshot{type.color, ToString(type.shape), type.frame_color});
  }
  for (const auto& [name, type] : ontology_.ontology_relation()) {
    dest.ontology_relation.try_emplace(name, RelationTypeSnapshot{type.color, ToString(type.arrow),
                                                                  type.symmetric, type.transitive});
  }

  for (NodeId i = 0; i < next_id_node_; ++i) {
    if (node_states_[i] == LifeState::Alive) {
      dest.nodes.push_back(nodes_[i]);
      dest.positions.push_back(positions_[i]);
    }
  }

  for (RelationId i = 0; i < next_id_relation_; ++i) {
    if (relation_states_[i] == LifeState::Alive) {
      dest.relations.push_back(relations_[i]);
    }
  }

  return dest;
}

// Exact == on stored doubles is required for session/storage identity; no epsilon.
bool Graph::SessionEqual(const Graph& other) const {
  if (next_id_node_ != other.next_id_node_ || next_id_relation_ != other.next_id_relation_ ||
      nodes_ != other.nodes_ || relations_ != other.relations_ || positions_ != other.positions_ ||
      ontology_ != other.ontology_ || access_.size() != other.access_.size() ||
      node_states_ != other.node_states_ || relation_states_ != other.relation_states_) {
    return false;
  }

  for (const auto& [id, incident] : access_) {
    const auto it = other.access_.find(id);
    if (it == other.access_.end()) {
      return false;
    }
    std::vector<RelationId> lhs(incident.begin(), incident.end());
    std::vector<RelationId> rhs(it->second.begin(), it->second.end());
    std::sort(lhs.begin(), lhs.end());
    std::sort(rhs.begin(), rhs.end());
    if (lhs != rhs) {
      return false;
    }
  }
  return true;
}

}  // namespace ravel
