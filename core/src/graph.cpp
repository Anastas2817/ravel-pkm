#include "graph.hpp"

#include <cassert>
#include <unordered_set>

namespace ravel {

NodeId Graph::AddNode(std::string title, std::string type, std::string description, double size) {
  // validate
  if (!ontology_.HasNodeType(type)) {
    throw std::invalid_argument("Graph::AddNode non-existent type");
  }
  if (!IsValidSize(size)) {
    throw std::invalid_argument("Graph::AddNode non-positive size");
  }
  if (!IsValidCounter(next_id_node_ + 1, kMaxEntities)) {
    throw std::invalid_argument("Graph::AddNode id > kMaxEntities");
  }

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
    throw std::invalid_argument("Graph::ChangeNode non-existent Node");
  }
  if (!ontology_.HasNodeType(type)) {
    throw std::invalid_argument("Graph::ChangeNode non-existent type");
  }
  if (!IsValidSize(size)) {
    throw std::invalid_argument("Graph::ChangeNode non-positive/inf size");
  }

  // apply
  Node src = nodes_[id];
  if (title == src.title() && type == src.type() && description == src.description() &&
      size == src.size()) {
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
    throw std::invalid_argument("Graph::AddRelation non-existent type");
  }
  if (!HasNode(from)) {
    throw std::invalid_argument("Graph::AddRelation non-existent node from");
  }
  if (!HasNode(to)) {
    throw std::invalid_argument("Graph::AddRelation non-existent node to");
  }
  if (!IsValidCounter(next_id_relation_ + 1, kMaxEntities)) {
    throw std::invalid_argument("Graph::AddRelation id > kMaxEntities");
  }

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
    throw std::invalid_argument("Graph::ChangeRelation non-existent Relation");
  }
  if (!ontology_.HasRelationType(type)) {
    throw std::invalid_argument("Graph::ChangeRelation non-existent type");
  }

  // apply
  Relation src = relations_[id];
  if (type == src.type() && description == src.description()) {
    return src;
  }
  relations_[id] = Relation(id, src.from(), src.to(), type, description);
  return src;
}

std::vector<RelationId> Graph::ResolveRelationIds(NodeId from, NodeId to,
                                                  const std::string& type) const {
  // validate
  if (!HasNode(from) || !HasNode(to)) {
    throw std::invalid_argument("Graph::ResolveRelationId non-existent from/to");
  }
  if (!ontology_.HasRelationType(type)) {
    throw std::invalid_argument("Graph::ResolveRelationId non-existent type");
  }
  // apply
  std::vector<RelationId> result;
  const auto it = access_.find(from);
  if (it == access_.end()) {
    return result;
  }
  for (const RelationId id : it->second) {
    if (relations_[id].to() == to && relations_[id].type() == type) {
      result.push_back(id);
    }
  }
  return result;
}

NodeId Graph::AddNodeWithRelations(std::string title, const std::string& type,
                                   const std::vector<std::pair<NodeId, std::string>>& froms,
                                   const std::vector<std::pair<NodeId, std::string>>& tos,
                                   std::string description, double size) {
  // validate
  if (!ontology_.HasNodeType(type)) {
    throw std::invalid_argument("Graph::AddNodeWithRelations non-existent type");
  }
  if (!IsValidSize(size)) {
    throw std::invalid_argument("Graph::AddNodeWithRelations non-positive size");
  }
  for (const std::pair<NodeId, std::string>& from : froms) {
    if (!HasNode(from.first) || (!ontology_.HasRelationType(from.second))) {
      throw std::invalid_argument("Graph::AddNodeWithRelations non-existent from");
    }
  }
  for (const std::pair<NodeId, std::string>& to : tos) {
    if (!HasNode(to.first) || (!ontology_.HasRelationType(to.second))) {
      throw std::invalid_argument("Graph::AddNodeWithRelations non-existent to");
    }
  }
  if (!IsValidCounter(next_id_node_ + 1, kMaxEntities)) {
    throw std::invalid_argument("Graph::AddNodeWithRelations next_id_node > kMaxEntities");
  }
  if (!IsValidCounter(next_id_relation_ + froms.size() + tos.size(), kMaxEntities)) {
    throw std::invalid_argument("Graph::AddNodeWithRelations next_id_relation > kMaxEntities");
  }

  // apply
  const NodeId cur = AddNode(std::move(title), type, std::move(description), size);
  for (const std::pair<NodeId, std::string>& from : froms) {
    AddRelation(from.first, cur, from.second);
  }
  for (const std::pair<NodeId, std::string>& to : tos) {
    AddRelation(cur, to.first, to.second);
  }
  return cur;
}

std::set<NodeId> Graph::GetNeighbors(NodeId id) const {
  // validate
  if (!HasNode(id)) {
    throw std::invalid_argument("Graph::GetNeighbors non-existent Node");
  }

  // apply
  if (!access_.contains(id)) {
    return {};
  }

  std::set<NodeId> neighbors;
  for (const RelationId rid : access_.at(id)) {
    const Relation& r = relations_[rid];
    if (r.from() != id) {
      neighbors.insert(r.from());
    }
    if (r.to() != id) {
      neighbors.insert(r.to());
    }
  }
  return neighbors;
}

std::optional<Position> Graph::MoveNode(NodeId id, Position pos) {
  if (!HasNode(id) || !IsValidPosition(pos.x_, pos.y_)) {
    throw std::invalid_argument("Graph::MoveNode non-existent Node or move to nan/inf");
  }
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
      throw std::invalid_argument("Graph::Delete non-existent Node");
    }
    unique_n.insert(id);
  }
  std::set<RelationId> unique_r;
  for (const RelationId id : rel_ids) {
    if (!HasRelation(id)) {
      throw std::invalid_argument("Graph::Delete non-existent Relation");
    }
    unique_r.insert(id);
  }

  // apply
  for (const NodeId id : unique_n) {
    const std::vector<RelationId> incident(access_[id]);
    unique_r.insert(incident.begin(),
                    incident.end());  // by the invariant, only live relations are listed there
    access_.erase(id);
    node_states_[id] = LifeState::Restorable;
  }
  EraseRelations(unique_r);
  return {unique_r.begin(), unique_r.end()};
}

void Graph::EraseRelations(const std::set<RelationId>& unique_ids) {
  // The liveness of every relation id and the uniqueness of the argument are
  // validated by the caller (Delete). Endpoint liveness is NOT assumed: by
  // the time Delete calls this, the deleted nodes are already gone from
  // access_ — touching access_[dead] via operator[] would silently re-create
  // an empty entry, and find() on it would return end(). Hence the guards.
  for (const RelationId id : unique_ids) {
    relation_states_[id] = LifeState::Restorable;
    const NodeId from = relations_[id].from();
    const NodeId to = relations_[id].to();
    if (HasNode(from)) {
      access_[from].erase(std::find(access_[from].begin(), access_[from].end(), id));
    }
    if (to != from && HasNode(to)) {
      access_[to].erase(std::find(access_[to].begin(), access_[to].end(), id));
    }
  }
}

void Graph::RestoreNodes(std::vector<NodeId> ids) {
  // validate (asserts vanish under NDEBUG — [[maybe_unused]] keeps
  // -Werror quiet about the loop variable in Release)
  const std::set<NodeId> unique(ids.begin(), ids.end());
  for ([[maybe_unused]] const NodeId id : unique) {
    assert(id < next_id_node_);
    assert(node_states_[id] == LifeState::Restorable);
  }

  // apply
  for (const NodeId id : unique) {
    node_states_[id] = LifeState::Alive;
  }
}

void Graph::RestoreRelations(std::vector<RelationId> ids) {
  // validate (asserts vanish under NDEBUG — [[maybe_unused]] keeps
  // -Werror quiet about the loop variable in Release)
  const std::set<RelationId> unique(ids.begin(), ids.end());
  for ([[maybe_unused]] const RelationId id : unique) {
    assert(id < next_id_relation_);
    assert(relation_states_[id] == LifeState::Restorable);
    assert(HasNode(relations_[id].from()));
    assert(HasNode(relations_[id].to()));
  }

  // apply
  for (const RelationId id : unique) {
    relation_states_[id] = LifeState::Alive;
    access_[relations_[id].from()].push_back(id);
    if (relations_[id].to() != relations_[id].from()) {
      access_[relations_[id].to()].push_back(id);
    }
  }
}

// Cognitive complexity 42 > 25: intentional. This is a chain of fail-fast
// snapshot-invariant checks; decomposition into validators is a separate
// track (roadmap: accumulated validation errors, std::expected). Suppressed
// here rather than disabling the check globally.
Graph Graph::FromSnapshot(  // NOLINT(readability-function-cognitive-complexity)
    const GraphSnapshot& src) {
  // validate
  if (!IsValidCounter(src.next_id_node, kMaxEntities)) {
    throw std::runtime_error("Graph::FromSnapshot next_id_node > limit = 1 000 000");
  }
  if (!IsValidCounter(src.next_id_relation, kMaxEntities)) {
    throw std::runtime_error("Graph::FromSnapshot next_id_relation > limit = 1 000 000");
  }

  if (src.next_id_node == 0 && src.nodes.empty() && src.next_id_relation == 0 &&
      src.relations.empty()) {
    // Ontology must survive the empty-entities shortcut: a file can carry
    // types only (no nodes/relations yet) — dropping it would turn a valid
    // saved session into a graph where AddNode rejects every known type.
    Graph g;
    g.ontology_ = Ontology::FromSnapshot(src.ontology_node, src.ontology_relation);
    return g;
  }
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

  std::unordered_set<NodeId> alive_nodes;
  for (const Node& i : src.nodes) {
    // invariant 5
    if (!src.ontology_node.contains(i.type())) {
      throw std::runtime_error("Graph::FromSnapshot node with non-existent type");
    }
    // invariant 1
    if (!alive_nodes.insert(i.id()).second) {
      throw std::runtime_error("Graph::FromSnapshot node with repeated id");
    }
    if (i.id() >= src.next_id_node) {
      throw std::runtime_error("Graph::FromSnapshot node with id >= next_id");
    }
    if (!IsValidSize(i.size())) {
      throw std::runtime_error("Graph::FromSnapshot node with non-positive/nan/inf size");
    }
  }
  std::unordered_set<RelationId> alive_relations;
  for (const Relation& i : src.relations) {
    // invariant 5
    if (!src.ontology_relation.contains(i.type())) {
      throw std::runtime_error("Graph::FromSnapshot relation with non-existent type");
    }
    // invariant 4
    if (alive_nodes.count(i.from()) != 1) {
      throw std::runtime_error("Graph::FromSnapshot relation with non-existent from");
    }
    if (alive_nodes.count(i.to()) != 1) {
      throw std::runtime_error("Graph::FromSnapshot relation with non-existent to");
    }
    // invariant 1
    if (!alive_relations.insert(i.id()).second) {
      throw std::runtime_error("Graph::FromSnapshot relation with repeated id");
    }
    if (i.id() >= src.next_id_relation) {
      throw std::runtime_error("Graph::FromSnapshot relation with id >= next_id");
    }
  }

  for (const std::optional<Position>& pos : src.positions) {
    if ((pos != std::nullopt) && (!std::isfinite(pos->x_) || !std::isfinite(pos->y_))) {
      throw std::runtime_error("Graph::FromSnapshot node with nan/inf position");
    }
  }
  // apply
  Graph g;
  g.next_id_node_ = src.next_id_node;
  g.next_id_relation_ = src.next_id_relation;

  g.ontology_ = Ontology::FromSnapshot(src.ontology_node, src.ontology_relation);

  // placeholder ADR-002 11
  g.nodes_ = std::vector<Node>(src.next_id_node, Node(0, "", "", ""));
  g.positions_ = std::vector<std::optional<Position>>(src.next_id_node, std::nullopt);
  g.node_states_ = std::vector<LifeState>(src.next_id_node, LifeState::Dead);
  for (std::size_t i = 0; i < src.nodes.size(); ++i) {
    const Node& node = src.nodes[i];
    g.nodes_[node.id()] = node;
    g.positions_[node.id()] = src.positions[i];
    g.node_states_[node.id()] = LifeState::Alive;
  }
  // placeholder ADR-002 11
  g.relations_ = std::vector<Relation>(src.next_id_relation, Relation(0, 0, 0, ""));
  g.relation_states_ = std::vector<LifeState>(src.next_id_relation, LifeState::Dead);
  for (const Relation& relation : src.relations) {
    g.relations_[relation.id()] = relation;
    g.relation_states_[relation.id()] = LifeState::Alive;
    g.access_[relation.from()].push_back(relation.id());
    if (relation.to() != relation.from()) {
      g.access_[relation.to()].push_back(relation.id());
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
        name, NodeTypeSnapshot{type.color, ShapeToString(type.shape), type.frame_color});
  }
  for (const auto& [name, type] : ontology_.ontology_relation()) {
    dest.ontology_relation.try_emplace(
        name, RelationTypeSnapshot{type.color, ArrowToString(type.arrow), type.symmetric,
                                   type.transitive});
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
