#include "graph.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <format>
#include <new>
#include <set>
#include <string_view>
#include <tuple>
#include <vector>

namespace ravel {

#ifndef NDEBUG
void Graph::CheckNodeSlots() const noexcept {
  assert(node_states_.size() == positions_.size());
  assert(node_states_.size() == nodes_.size());
  assert(relation_states_.size() == relations_.size());
  for (std::size_t i = 0; i < nodes_.size(); ++i) {
    assert(std::isfinite(positions_[i].x) && std::isfinite(positions_[i].y));
    if (node_states_[i] == LifeState::Alive) {
      assert(ontology_.HasNodeType(nodes_[i].type));
      assert(nodes_[i].size > 0 && std::isfinite(nodes_[i].size));
    } else {
      assert(access_.find(i) == access_.end());
    }
  }
}

void Graph::CheckAccessEntries() const noexcept {
  // Only Alive nodes may have access_ keys; listed ids must be Alive and incident.
  for (const auto& [endpoint, list] : access_) {
    assert(HasNode(endpoint));
    for (const RelationId id : list) {
      assert(id < relations_.size());
      assert(relation_states_[id] == LifeState::Alive);
      assert(endpoint == relations_[id].from || endpoint == relations_[id].to);
    }
  }
}

void Graph::CheckLiveRelationsInAccess() const noexcept {
  const auto count_in = [](const auto& list, RelationId id) {
    return static_cast<std::size_t>(std::count(list.begin(), list.end(), id));
  };
  for (std::size_t id = 0; id < relations_.size(); ++id) {
    if (relation_states_[id] != LifeState::Alive) {
      continue;  // Non-Alive ids are already proven absent from access_ entries.
    }
    const Relation& rel = relations_[id];
    assert(HasNode(rel.from) && HasNode(rel.to));
    assert(ontology_.HasRelationType(rel.type));
    // Exactly once per endpoint list; with CheckAccessEntries this forbids
    // duplicates and placement under foreign nodes (loop appears once).
    const auto from_it = access_.find(rel.from);
    assert(from_it != access_.end() && count_in(from_it->second, id) == 1);
    if (rel.to != rel.from) {
      const auto to_it = access_.find(rel.to);
      assert(to_it != access_.end() && count_in(to_it->second, id) == 1);
    }
  }
}

void Graph::CheckUniqueLiveRelationTuples() const noexcept {
  try {
    std::set<std::tuple<NodeId, NodeId, std::string_view>> seen;
    for (std::size_t i = 0; i < relations_.size(); ++i) {
      if (relation_states_[i] != LifeState::Alive) {
        continue;
      }
      const Relation& r = relations_[i];
      const bool symmetric =
          ontology_.HasRelationType(r.type) && ontology_.ResolveRelation(r.type).symmetric;
      const NodeId lo = symmetric ? std::min(r.from, r.to) : r.from;
      const NodeId hi = symmetric ? std::max(r.from, r.to) : r.to;
      assert(seen.emplace(lo, hi, r.type).second);
    }
  } catch (const std::bad_alloc&) {
    // Debug-only check runs after apply and must stay noexcept (incl. fault-injection tests).
    return;
  }
}
#endif

void Graph::ReserveNode(NodeId needed) {
  const std::size_t capacity = nodes_.capacity();
  if (needed <= capacity) {
    return;
  }

  const std::size_t doubled = std::max(needed, capacity * 2);

  node_states_.reserve(doubled);
  positions_.reserve(doubled);
  nodes_.reserve(doubled);
}

void Graph::ReserveRelation(RelationId needed) {
  const std::size_t capacity = relations_.capacity();

  if (needed <= capacity) {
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

InsertNodeResult Graph::InsertNode(NodeId id, std::string title, std::string type,
                                   std::string description, double size, Position position) {
  // validate (all checks run before any state mutation)
  std::vector<InsertError> errors;
  if (id >= kMaxEntities) {
    errors.push_back({InsertErrorCode::IdOutOfRange,
                      std::format("id={} exceeds limit {}", id, kMaxEntities),
                      std::vector<InsertErrorArg>{id, kMaxEntities}});
  }
  if (id < nodes_.size() && node_states_[id] != LifeState::Dead) {
    errors.push_back({InsertErrorCode::IdAlreadyInUse,
                      std::format("id={} slot already occupied", id),
                      std::vector<InsertErrorArg>{id}});
  }
  if (!ontology_.HasNodeType(type)) {
    errors.push_back({InsertErrorCode::UnknownType,
                      std::format("id={} unknown type '{}'", id, type),
                      std::vector<InsertErrorArg>{id, type}});
  }
  if (!IsPositiveFinite(size)) {
    errors.push_back({InsertErrorCode::InvalidSize, std::format("id={} invalid size {}", id, size),
                      std::vector<InsertErrorArg>{id, size}});
  }
  if (!std::isfinite(position.x) || !std::isfinite(position.y)) {
    errors.push_back({InsertErrorCode::InvalidPosition,
                      std::format("id={} non-finite position ({}, {})", id, position.x, position.y),
                      std::vector<InsertErrorArg>{id, position.x, position.y}});
  }
  if (!errors.empty()) {
    return std::unexpected(std::move(errors));
  }
  // Reserve capacity for all node vectors upfront so resize below never allocates.
  ReserveNode(id + 1);

  // apply (Dead placeholders for gaps via resize defaults)
  const std::size_t slots = static_cast<std::size_t>(id) + 1;
  if (nodes_.size() < slots) {
    nodes_.resize(slots);
    positions_.resize(slots, Position{0.0, 0.0});
    node_states_.resize(slots, LifeState::Dead);
  }
  nodes_[id] = Node{std::move(title), std::move(type), std::move(description), size};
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
    throw DomainError(std::format("Graph::ChangeNode non-existent Node id={}", id));
  }
  if (!ontology_.HasNodeType(type)) {
    throw DomainError(std::format("Graph::ChangeNode id={} non-existent type '{}'", id, type));
  }
  if (!IsPositiveFinite(size)) {
    throw DomainError(std::format("Graph::ChangeNode id={} non-positive/inf size {}", id, size));
  }

  // apply
  Node src = nodes_[id];
  if (title == src.title && type == src.type && description == src.description &&
      size == src.size) {
    CheckInvariants();
    return src;
  }
  nodes_[id] = Node(title, type, description, size);
  CheckInvariants();
  return src;
}

bool Graph::HasRelation(RelationId id) const noexcept {
  return id < relations_.size() && relation_states_[id] == LifeState::Alive;
}

InsertRelationResult Graph::InsertRelation(RelationId id, NodeId from, NodeId to, std::string type,
                                           std::string description) {
  // validate (all checks run before any state mutation)
  std::vector<InsertError> errors;
  if (id >= kMaxEntities) {
    errors.push_back({InsertErrorCode::IdOutOfRange,
                      std::format("id={} exceeds limit {}", id, kMaxEntities),
                      std::vector<InsertErrorArg>{id, kMaxEntities}});
  }
  if (id < relations_.size() && relation_states_[id] != LifeState::Dead) {
    errors.push_back({InsertErrorCode::IdAlreadyInUse,
                      std::format("id={} slot already occupied", id),
                      std::vector<InsertErrorArg>{id}});
  }
  if (!ontology_.HasRelationType(type)) {
    errors.push_back({InsertErrorCode::UnknownType,
                      std::format("id={} unknown type '{}'", id, type),
                      std::vector<InsertErrorArg>{id, type}});
  }
  if (!HasNode(from) || !HasNode(to)) {
    errors.push_back({InsertErrorCode::UnknownEndpoint,
                      std::format("id={} dead endpoint from={} to={}", id, from, to),
                      std::vector<InsertErrorArg>{id, from, to}});
  }
  if (HasConflictingRelation(from, to, type, std::nullopt)) {
    errors.push_back({InsertErrorCode::DuplicateRelation,
                      std::format("id={} duplicate from={} to={} type='{}'", id, from, to, type),
                      std::vector<InsertErrorArg>{id, from, to, type}});
  }
  if (!errors.empty()) {
    return std::unexpected(std::move(errors));
  }
  // Reserve node/relation/access capacity upfront so resize and push_back below never allocate.
  ReserveRelation(id + 1);
  ReserveAccess(from, to);

  // apply (Dead placeholders for gaps via resize defaults)
  const std::size_t slots = static_cast<std::size_t>(id) + 1;
  if (relations_.size() < slots) {
    relations_.resize(slots);
    relation_states_.resize(slots, LifeState::Dead);
  }
  relations_[id] = Relation{from, to, std::move(type), std::move(description)};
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
    throw DomainError(std::format("Graph::ChangeRelation non-existent Relation id={}", id));
  }
  if (!ontology_.HasRelationType(type)) {
    throw DomainError(std::format("Graph::ChangeRelation id={} non-existent type '{}'", id, type));
  }
  const Relation& cur = relations_[id];
  if (HasConflictingRelation(cur.from, cur.to, type, id)) {
    throw DomainError(std::format("Graph::ChangeRelation id={} duplicate from={} to={} type='{}'",
                                  id, cur.from, cur.to, type));
  }

  // apply
  Relation src = relations_[id];
  if (type == src.type && description == src.description) {
    CheckInvariants();
    return src;
  }
  relations_[id] = Relation(src.from, src.to, type, description);
  CheckInvariants();
  return src;
}

bool Graph::HasConflictingRelation(NodeId from, NodeId to, const std::string& type,
                                   std::optional<RelationId> ignore_id) const {
  const bool symmetric =
      ontology_.HasRelationType(type) && ontology_.ResolveRelation(type).symmetric;
  // access_[from] holds incident edges of both orientations; absent if from is not Alive.
  const auto it = access_.find(from);
  if (it == access_.end()) {
    return false;
  }
  for (const RelationId id : it->second) {
    if (ignore_id.has_value() && id == *ignore_id) {
      continue;
    }
    const Relation& r = relations_[id];
    if (r.type == type &&
        ((r.from == from && r.to == to) || (symmetric && r.from == to && r.to == from))) {
      return true;
    }
  }
  return false;
}

std::optional<RelationId> Graph::ResolveRelationId(NodeId from, NodeId to,
                                                   const std::string& type) const {
  // validate
  if (!HasNode(from) || !HasNode(to)) {
    throw DomainError(std::format("Graph::ResolveRelationId non-existent from={} to={}", from, to));
  }
  if (!ontology_.HasRelationType(type)) {
    throw DomainError(std::format("Graph::ResolveRelationId non-existent type '{}'", type));
  }

  // apply (for symmetric types the reversed edge is also listed in access_[from])
  const bool symmetric = ontology_.ResolveRelation(type).symmetric;
  const auto it = access_.find(from);
  if (it == access_.end()) {
    return std::nullopt;
  }
  for (const RelationId id : it->second) {
    const Relation& r = relations_[id];
    if (r.type == type &&
        ((r.from == from && r.to == to) || (symmetric && r.from == to && r.to == from))) {
      return id;
    }
  }
  return std::nullopt;
}

Position Graph::MoveNode(NodeId id, Position pos) {
  // validate
  if (!HasNode(id)) {
    throw DomainError(std::format("Graph::MoveNode non-existent Node id={}", id));
  }
  if (!std::isfinite(pos.x) || !std::isfinite(pos.y)) {
    throw DomainError(
        std::format("Graph::MoveNode id={} non-finite position ({}, {})", id, pos.x, pos.y));
  }

  // apply
  const Position prev_pos = positions_[id];
  positions_[id] = pos;
  CheckInvariants();
  return prev_pos;
}

std::set<RelationId> Graph::Delete(const std::set<NodeId>& node_ids,
                                   const std::set<RelationId>& rel_ids) {
  // validate
  for (const NodeId id : node_ids) {
    if (!HasNode(id)) {
      throw DomainError(std::format("Graph::Delete non-existent Node id={}", id));
    }
  }
  for (const RelationId id : rel_ids) {
    if (!HasRelation(id)) {
      throw DomainError(std::format("Graph::Delete non-existent Relation id={}", id));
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
  CheckInvariants();
  return result;
}

void Graph::EraseRelations(const std::set<RelationId>& unique_ids) {
  // Deleted endpoints are already absent from access_; never recreate empty keys.
  const auto detach_from_access = [this](NodeId endpoint, RelationId id) {
    const auto entry = access_.find(endpoint);
    if (entry == access_.end()) {
      return;
    }
    const auto it = std::find(entry->second.begin(), entry->second.end(), id);
    assert(it != entry->second.end());
    if (it != entry->second.end()) {
      entry->second.erase(it);
    }
  };

  // Non-throwing apply phase: throwing after Delete mutated nodes breaks atomicity.
  for (const RelationId id : unique_ids) {
    assert(id < relation_states_.size() && relation_states_[id] == LifeState::Alive);
    if (id >= relation_states_.size() || relation_states_[id] != LifeState::Alive) {
      continue;
    }
    relation_states_[id] = LifeState::Restorable;
    const NodeId from = relations_[id].from;
    const NodeId to = relations_[id].to;
    detach_from_access(from, id);
    if (to != from) {
      detach_from_access(to, id);
    }
  }
}

void Graph::ValidateRestoreRelations(const std::set<NodeId>& node_ids,
                                     const std::set<RelationId>& rel_ids) const {
  const auto available = [this, &node_ids](NodeId id) {
    return HasNode(id) || node_ids.contains(id);
  };
  std::set<std::tuple<NodeId, NodeId, std::string>> batch_tuples;
  for (const RelationId id : rel_ids) {
    if (id >= relation_states_.size() || relation_states_[id] != LifeState::Restorable) {
      throw DomainError(std::format("Graph::Restore non-Restorable Relation id={}", id));
    }
    if (!available(relations_[id].from) || !available(relations_[id].to)) {
      throw DomainError(
          std::format("Graph::Restore Relation id={} endpoint is not alive (from={} to={})", id,
                      relations_[id].from, relations_[id].to));
    }
    const Relation& cur = relations_[id];
    const bool symmetric =
        ontology_.HasRelationType(cur.type) && ontology_.ResolveRelation(cur.type).symmetric;
    const NodeId lo = symmetric ? std::min(cur.from, cur.to) : cur.from;
    const NodeId hi = symmetric ? std::max(cur.from, cur.to) : cur.to;
    if (HasConflictingRelation(cur.from, cur.to, cur.type, std::nullopt) ||
        !batch_tuples.emplace(lo, hi, cur.type).second) {
      throw DomainError(
          std::format("Graph::Restore Relation id={} duplicate from={} to={} type='{}'", id,
                      cur.from, cur.to, cur.type));
    }
  }
}

void Graph::Restore(const std::set<NodeId>& node_ids, const std::set<RelationId>& rel_ids) {
  // validate
  for (const NodeId id : node_ids) {
    if (id >= node_states_.size() || node_states_[id] != LifeState::Restorable) {
      throw DomainError(std::format("Graph::Restore non-Restorable Node id={}", id));
    }
  }
  ValidateRestoreRelations(node_ids, rel_ids);

  // Count incident restored relations per endpoint (self-loops count once).
  std::map<NodeId, std::size_t> extra;
  for (const RelationId id : rel_ids) {
    ++extra[relations_[id].from];
    if (relations_[id].to != relations_[id].from) {
      ++extra[relations_[id].to];
    }
  }

  // Reserve full access_ capacity before touching any state so push_back in apply
  // cannot allocate. Capacity changes on existing vectors are unobservable; keys
  // inserted during this pass are erased on failure.
  std::set<NodeId> missing_access;
  try {
    for (const auto& [endpoint, count] : extra) {
      if (!access_.contains(endpoint)) {
        missing_access.insert(endpoint);
      }
      auto& incident = access_[endpoint];
      incident.reserve(incident.size() + count);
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
  CheckInvariants();
}

std::string Graph::FormatInsertErrors(const InsertErrors& errors) {
  std::string out;
  for (const InsertError& e : errors) {
    if (!out.empty()) {
      out += "; ";
    }
    out += e.context;
  }
  return out;
}

FromSnapshotResult Graph::FromSnapshot(const GraphSnapshot& src) {
  Graph g;
  // Collect ontology and entity errors in one pass (no fail-fast between them): take the
  // partial ontology of valid types from the error struct and keep validating nodes/relations.
  OntologyErrors ontology_errors;
  auto ontology = Ontology::FromSnapshot(src.ontology_node, src.ontology_relation);
  if (ontology) {
    g.ontology_ = std::move(*ontology);
  } else {
    g.ontology_ = std::move(ontology.error().partial);
    ontology_errors = std::move(ontology.error().errors);
  }

  // Reserve by the last id without sorting: Save/SaveAs writes ascending ids (so
  // back() is max), and an unsorted hand-edited snapshot simply falls back to
  // amortized growth. Out-of-range ids skip reserve and are rejected in Insert*.
  if (!src.nodes.empty() && src.nodes.back().id < kMaxEntities) {
    g.ReserveNode(src.nodes.back().id + 1);
  }
  if (!src.relations.empty() && src.relations.back().id < kMaxEntities) {
    g.ReserveRelation(src.relations.back().id + 1);
  }

  // Nodes before relations so InsertRelation sees live endpoints; all graph
  // invariants (types, ids, sizes, positions, duplicate edges) are enforced by Insert*.
  InsertErrors insert_errors;
  for (const NodeSnapshot& node : src.nodes) {
    const InsertNodeResult result =
        g.InsertNode(node.id, node.title, node.type, node.description, node.size, node.position);
    if (!result) {
      insert_errors.insert(insert_errors.end(), result.error().begin(), result.error().end());
    }
  }
  for (const RelationSnapshot& relation : src.relations) {
    const InsertRelationResult result = g.InsertRelation(relation.id, relation.from, relation.to,
                                                         relation.type, relation.description);
    if (!result) {
      insert_errors.insert(insert_errors.end(), result.error().begin(), result.error().end());
    }
  }

  if (!ontology_errors.empty() || !insert_errors.empty()) {
    return std::unexpected(
        GraphFromSnapshotError{std::move(ontology_errors), std::move(insert_errors)});
  }

  g.CheckInvariants();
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
          NodeSnapshot{i, node.title, node.type, node.description, node.size, positions_[i]});
    }
  }

  const RelationId rel_slots = RelationSlotCount();
  for (RelationId i = 0; i < rel_slots; ++i) {
    if (relation_states_[i] == LifeState::Alive) {
      const Relation& relation = relations_[i];
      dest.relations.push_back(
          RelationSnapshot{i, relation.from, relation.to, relation.type, relation.description});
    }
  }
  return dest;
}

// Exact == on stored doubles is required for session/storage identity; no epsilon.
bool Graph::SessionEqual(const Graph& other) const {
  if (nodes_.size() != other.nodes_.size() || relations_.size() != other.relations_.size() ||
      nodes_ != other.nodes_ || relations_ != other.relations_ || positions_ != other.positions_ ||
      ontology_ != other.ontology_ || node_states_ != other.node_states_ ||
      relation_states_ != other.relation_states_) {
    return false;
  }

  // Invariant 2 allows both missing keys and empty lists for isolated nodes: compare non-empty
  // only.
  const auto non_empty_count = [](const std::map<NodeId, std::vector<RelationId>>& m) {
    std::size_t count = 0;
    for (const auto& entry : m) {
      if (!entry.second.empty()) {
        ++count;
      }
    }
    return count;
  };
  if (non_empty_count(access_) != non_empty_count(other.access_)) {
    return false;
  }

  for (const auto& [id, incident] : access_) {
    if (incident.empty()) {
      continue;
    }
    const auto it = other.access_.find(id);
    if (it == other.access_.end() || it->second.empty()) {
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
