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

NodeId Graph::InsertNode(NodeId id, std::string title, std::string type, std::string description,
                         double size, Position position) {
  // validate (all checks run before any state mutation)
  if (id >= kMaxEntities) {
    throw DomainError(std::format("Graph::InsertNode id={} exceeds limit {}", id, kMaxEntities));
  }
  if (id < nodes_.size() && node_states_[id] != LifeState::Dead) {
    throw DomainError(std::format("Graph::InsertNode id={} slot already occupied", id));
  }
  if (!ontology_.HasNodeType(type)) {
    throw DomainError(std::format("Graph::InsertNode id={} unknown type '{}'", id, type));
  }
  if (!IsPositiveFinite(size)) {
    throw DomainError(std::format("Graph::InsertNode id={} invalid size {}", id, size));
  }
  if (!std::isfinite(position.x) || !std::isfinite(position.y)) {
    throw DomainError(std::format("Graph::InsertNode id={} non-finite position", id));
  }
  // Reserve capacity for all node vectors upfront so resize below never allocates.
  ReserveNode(id + 1);

  // apply (Dead placeholders for gaps via resize defaults)
  const std::size_t slots = static_cast<std::size_t>(id) + 1;
  nodes_.resize(slots);
  positions_.resize(slots, Position{0.0, 0.0});
  node_states_.resize(slots, LifeState::Dead);
  nodes_[id] = Node{id, std::move(title), std::move(type), std::move(description), size};
  positions_[id] = position;
  node_states_[id] = LifeState::Alive;
  return id;
}

bool Graph::HasNode(NodeId id) const noexcept {
  return id < nodes_.size() && node_states_[id] == LifeState::Alive;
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
  return id < relations_.size() && relation_states_[id] == LifeState::Alive;
}

RelationId Graph::InsertRelation(RelationId id, NodeId from, NodeId to, std::string type,
                                 std::string description) {
  // validate (all checks run before any state mutation)
  if (id >= kMaxEntities) {
    throw DomainError(
        std::format("Graph::InsertRelation id={} exceeds limit {}", id, kMaxEntities));
  }
  if (id < relations_.size() && relation_states_[id] != LifeState::Dead) {
    throw DomainError(std::format("Graph::InsertRelation id={} slot already occupied", id));
  }
  if (!ontology_.HasRelationType(type)) {
    throw DomainError(std::format("Graph::InsertRelation id={} unknown type '{}'", id, type));
  }
  if (!HasNode(from) || !HasNode(to)) {
    throw DomainError(
        std::format("Graph::InsertRelation id={} dead endpoint from={} to={}", id, from, to));
  }
  const auto access_it = access_.find(from);
  if (access_it != access_.end()) {
    for (const RelationId rel_id : access_it->second) {
      const Relation& rel = relations_[rel_id];
      if (rel.from == from && rel.to == to && rel.type == type) {
        throw DomainError(std::format(
            "Graph::InsertRelation id={} duplicate from={} to={} type='{}'", id, from, to, type));
      }
    }
  }
  // Reserve node/relation/access capacity upfront so resize and push_back below never allocate.
  ReserveRelation(id + 1);
  ReserveAccess(from, to);

  // apply (Dead placeholders for gaps via resize defaults)
  relations_.resize(static_cast<std::size_t>(id) + 1);
  relation_states_.resize(static_cast<std::size_t>(id) + 1, LifeState::Dead);
  relations_[id] = Relation{id, from, to, std::move(type), std::move(description)};
  relation_states_[id] = LifeState::Alive;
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

Position Graph::MoveNode(NodeId id, Position pos) {
  // validate
  if (!HasNode(id) || !std::isfinite(pos.x) || !std::isfinite(pos.y)) {
    throw DomainError("Graph::MoveNode non-existent Node or move to nan/inf");
  }

  // apply
  const Position prev_pos = positions_[id];
  positions_[id] = pos;
  return prev_pos;
}

std::set<RelationId> Graph::Delete(const std::set<NodeId>& node_ids,
                                   const std::set<RelationId>& rel_ids) {
  // validate
  for (const NodeId id : node_ids) {
    if (!HasNode(id)) {
      throw DomainError("Graph::Delete non-existent Node");
    }
  }
  for (const RelationId id : rel_ids) {
    if (!HasRelation(id)) {
      throw DomainError("Graph::Delete non-existent Relation");
    }
  }

  // build the cascade result before apply so set allocations cannot break atomicity
  std::set<RelationId> result = rel_ids;
  for (const NodeId id : node_ids) {
    const auto it = access_.find(id);
    if (it != access_.end()) {
      result.insert(it->second.begin(), it->second.end());
    }
  }

  // apply
  for (const NodeId id : node_ids) {
    access_.erase(id);
    node_states_[id] = LifeState::Restorable;
  }
  EraseRelations(result);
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

void Graph::Restore(const std::set<NodeId>& node_ids, const std::set<RelationId>& rel_ids) {
  // validate
  for (const NodeId id : node_ids) {
    if (id >= node_states_.size() || node_states_[id] != LifeState::Restorable) {
      throw DomainError("Graph::Restore non-Restorable Node");
    }
  }
  const auto available = [this, &node_ids](NodeId id) {
    return HasNode(id) || node_ids.contains(id);
  };
  for (const RelationId id : rel_ids) {
    if (id >= relation_states_.size() || relation_states_[id] != LifeState::Restorable) {
      throw DomainError("Graph::Restore non-Restorable Relation");
    }
    if (!available(relations_[id].from) || !available(relations_[id].to)) {
      throw DomainError("Graph::Restore Relation endpoint is not alive");
    }
  }

  // prepare access_ before touching any state so a failed allocation leaves the graph unchanged
  std::set<NodeId> missing_access;
  for (const RelationId id : rel_ids) {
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
    for (const RelationId id : rel_ids) {
      ReserveAccess(relations_[id].from, relations_[id].to);
    }
  } catch (...) {
    for (const NodeId id : missing_access) {
      access_.erase(id);
    }
    throw;
  }

  // apply (capacity is already reserved, so push_back does not allocate)
  for (const NodeId id : node_ids) {
    node_states_[id] = LifeState::Alive;
  }
  for (const RelationId id : rel_ids) {
    relation_states_[id] = LifeState::Alive;
    access_[relations_[id].from].push_back(id);
    if (relations_[id].to != relations_[id].from) {
      access_[relations_[id].to].push_back(id);
    }
  }
}

namespace {

using LiveNodeIds = std::unordered_set<NodeId>;

LiveNodeIds ValidateSnapshotNodes(const GraphSnapshot& src, std::uint64_t max_entities) {
  LiveNodeIds alive_nodes;
  for (const NodeSnapshot& node : src.nodes) {
    if (!src.ontology_node.contains(node.type)) {
      throw std::runtime_error("Graph::FromSnapshot node with non-existent type");
    }
    if (!alive_nodes.insert(node.id).second) {
      throw std::runtime_error("Graph::FromSnapshot node with repeated id");
    }
    if (node.id >= max_entities) {
      throw std::runtime_error("Graph::FromSnapshot node id >= limit");
    }
    if (!IsPositiveFinite(node.size)) {
      throw std::runtime_error("Graph::FromSnapshot node with non-positive/nan/inf size");
    }
    if (!std::isfinite(node.position.x) || !std::isfinite(node.position.y)) {
      throw std::runtime_error("Graph::FromSnapshot node with nan/inf position");
    }
  }
  return alive_nodes;
}

void ValidateSnapshotRelations(const GraphSnapshot& src, const LiveNodeIds& alive_nodes,
                               std::uint64_t max_entities) {
  std::unordered_set<RelationId> alive_relations;
  for (const RelationSnapshot& relation : src.relations) {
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
    if (relation.id >= max_entities) {
      throw std::runtime_error("Graph::FromSnapshot relation id >= limit");
    }
  }
}

template <typename T>
NodeId SlotsNeeded(const std::vector<T>& items) {
  NodeId slots = 0;
  for (const T& item : items) {
    slots = std::max(slots, item.id + 1);
  }
  return slots;
}

}  // namespace

Graph Graph::FromSnapshot(const GraphSnapshot& src) {
  // validate (also runs for a types-only snapshot)
  const LiveNodeIds alive_nodes = ValidateSnapshotNodes(src, kMaxEntities);
  ValidateSnapshotRelations(src, alive_nodes, kMaxEntities);

  // apply; slot count is max live id + 1, historical gaps stay Dead (ADR-002).
  Graph g;
  g.ontology_ = Ontology::FromSnapshot(src.ontology_node, src.ontology_relation);

  const NodeId node_slots = SlotsNeeded(src.nodes);
  g.nodes_ = std::vector<Node>(node_slots, Node(0, "", "", "", 1.0));
  g.positions_ = std::vector<Position>(node_slots, Position{0.0, 0.0});
  g.node_states_ = std::vector<LifeState>(node_slots, LifeState::Dead);
  for (const NodeSnapshot& node : src.nodes) {
    g.nodes_[node.id] = Node{node.id, node.title, node.type, node.description, node.size};
    g.positions_[node.id] = node.position;
    g.node_states_[node.id] = LifeState::Alive;
  }

  const RelationId rel_slots = SlotsNeeded(src.relations);
  g.relations_ = std::vector<Relation>(rel_slots, Relation(0, 0, 0, "", ""));
  g.relation_states_ = std::vector<LifeState>(rel_slots, LifeState::Dead);
  for (const RelationSnapshot& relation : src.relations) {
    g.relations_[relation.id] =
        Relation{relation.id, relation.from, relation.to, relation.type, relation.description};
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
  for (const auto& [name, type] : ontology_.ontology_node()) {
    dest.ontology_node.try_emplace(
        name, NodeTypeSnapshot{type.color, ToString(type.shape), type.frame_color});
  }
  for (const auto& [name, type] : ontology_.ontology_relation()) {
    dest.ontology_relation.try_emplace(name, RelationTypeSnapshot{type.color, ToString(type.arrow),
                                                                  type.symmetric, type.transitive});
  }

  const NodeId node_slots = NodeSlotCount();
  for (NodeId i = 0; i < node_slots; ++i) {
    if (node_states_[i] == LifeState::Alive) {
      const Node& node = nodes_[i];
      dest.nodes.push_back(
          NodeSnapshot{node.id, node.title, node.type, node.description, node.size, positions_[i]});
    }
  }

  const RelationId rel_slots = RelationSlotCount();
  for (RelationId i = 0; i < rel_slots; ++i) {
    if (relation_states_[i] == LifeState::Alive) {
      const Relation& relation = relations_[i];
      dest.relations.push_back(RelationSnapshot{relation.id, relation.from, relation.to,
                                                relation.type, relation.description});
    }
  }

  return dest;
}

// Exact == on stored doubles is required for session/storage identity; no epsilon.
bool Graph::SessionEqual(const Graph& other) const {
  if (nodes_.size() != other.nodes_.size() || relations_.size() != other.relations_.size() ||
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
