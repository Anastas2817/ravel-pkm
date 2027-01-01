#ifndef RAVEL_CORE_INCLUDE_GRAPH_HPP_
#define RAVEL_CORE_INCLUDE_GRAPH_HPP_

#include "domain_error.hpp"
#include "graphsnapshot.hpp"
#include "ontology.hpp"

#include <concepts>
#include <cstdint>
#include <expected>
#include <format>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace ravel {

/// Node data without identity: its slot index in Graph is its id. Invariants are Graph's.
struct Node {
  bool operator==(const Node&) const = default;

  std::string title;
  std::string type;
  std::string description;
  double size = 1;
};

/// Directed edge data from `from` to `to`; its id is the slot index in Graph. Invariants are
/// Graph's.
struct Relation {
  bool operator==(const Relation&) const = default;

  NodeId from = 0;
  NodeId to = 0;
  std::string type;
  std::string description;
};

/// Callback over live nodes as (id, node); return false to stop iteration.
template <typename Fn>
concept LiveNodeCallback =
    std::invocable<Fn&, NodeId, const Node&> &&
    std::convertible_to<std::invoke_result_t<Fn&, NodeId, const Node&>, bool>;

/// Callback over live relations as (id, relation); return false to stop iteration.
template <typename Fn>
concept LiveRelationCallback =
    std::invocable<Fn&, RelationId, const Relation&> &&
    std::convertible_to<std::invoke_result_t<Fn&, RelationId, const Relation&>, bool>;

enum class LifeState : std::uint8_t {
  Dead,        ///< Historical snapshot gap; cannot be restored.
  Restorable,  ///< Soft-deleted in this session.
  Alive        ///< Present in the graph.
};

enum class InsertErrorCode : uint8_t {
  IdOutOfRange,
  IdAlreadyInUse,
  UnknownType,
  InvalidSize,
  InvalidPosition,
  UnknownEndpoint,
  DuplicateRelation
};

/// Insert failure; args by code: IdOutOfRange(id,max), IdAlreadyInUse(id), UnknownType(id,type),
/// InvalidSize(id,size), InvalidPosition(id,x,y), UnknownEndpoint(id,from,to),
/// DuplicateRelation(id,from,to,type).
/// Structured argument of an InsertError: id/limit uint64, size/coords double or type string.
using InsertErrorArg = std::variant<std::uint64_t, double, std::string>;

struct InsertError {
  InsertErrorCode code;
  std::string context;
  std::vector<InsertErrorArg> args;
};

using InsertErrors = std::vector<InsertError>;
using InsertNodeResult = std::expected<NodeId, InsertErrors>;
using InsertRelationResult = std::expected<RelationId, InsertErrors>;

/// Validation failure of Graph::FromSnapshot grouped by source (root causes first by group).
struct GraphFromSnapshotError {
  OntologyErrors ontology;
  InsertErrors insert;

  bool empty() const noexcept {
    return ontology.empty() && insert.empty();
  }
};

class Graph;

using FromSnapshotResult = std::expected<Graph, GraphFromSnapshotError>;

/// Owns the knowledge map and enforces its cross-entity invariants.
class Graph {
 public:
  /// @return Number of allocated slots (index capacity), not the live node count.
  [[nodiscard]] NodeId NodeSlotCount() const noexcept {
    return static_cast<NodeId>(nodes_.size());
  }
  /// @return Number of allocated relation slots, not the live relation count.
  [[nodiscard]] RelationId RelationSlotCount() const noexcept {
    return static_cast<RelationId>(relations_.size());
  }

  /// @return Small node type dictionary by value (independent copy); copying is cheap.
  [[nodiscard]] NodeTypes node_types() const {
    return ontology_.ontology_node();
  }
  /// @return Small relation type dictionary by value (independent copy); copying is cheap.
  [[nodiscard]] RelationTypes relation_types() const {
    return ontology_.ontology_relation();
  }
  /// @throws DomainError if the name exists, a color is invalid, or shape is out of range.
  void AddNodeType(std::string name, std::string color, Shape shape, std::string frame_color) {
    ontology_.AddNodeType(std::move(name), std::move(color), shape, std::move(frame_color));
    CheckInvariants();
  }
  /// @throws DomainError if the name exists, color is invalid, or arrow is out of range.
  void AddRelationType(std::string name, std::string color, Arrow arrow, bool symmetric,
                       bool transitive) {
    ontology_.AddRelationType(std::move(name), std::move(color), arrow, symmetric, transitive);
    CheckInvariants();
  }
  /// @throws DomainError if the node type is unknown.
  [[nodiscard]] NodeType ResolveNode(const std::string& name) const {
    return ontology_.ResolveNode(name);
  }
  /// @throws DomainError if the relation type is unknown.
  [[nodiscard]] RelationType ResolveRelation(const std::string& name) const {
    return ontology_.ResolveRelation(name);
  }

  /// @throws DomainError if the node is not alive.
  [[nodiscard]] Node GetNode(NodeId id) const {
    if (!HasNode(id)) {
      throw DomainError(std::format("Graph::GetNode non-existent Node id={}", id));
    }
    return nodes_[id];
  }
  /// @throws DomainError if the node is not alive.
  [[nodiscard]] Position GetPosition(NodeId id) const {
    if (!HasNode(id)) {
      throw DomainError(std::format("Graph::GetPosition non-existent Node id={}", id));
    }
    return positions_[id];
  }
  /// @return Id of the new node.
  /// @throws DomainError if the type is unknown, size or position is non-finite/invalid,
  /// or the id limit is reached.
  NodeId AddNode(std::string title, std::string type, std::string description = "", double size = 1,
                 Position position = {0.0, 0.0}) {
    const InsertNodeResult result = InsertNode(NodeSlotCount(), std::move(title), std::move(type),
                                               std::move(description), size, position);
    if (!result) {
      throw DomainError("Graph::AddNode: " + FormatInsertErrors(result.error()));
    }
    CheckInvariants();
    return result.value();
  }
  /// @return true if a node with this id is Alive.
  [[nodiscard]] bool HasNode(NodeId id) const noexcept;
  /// @return Node before the change, for undo.
  /// @throws DomainError if the node is dead, type is unknown, or size is invalid.
  Node ChangeNode(NodeId id, const std::string& title, const std::string& type,
                  const std::string& description, double size);
  /// @return Id of the new relation.
  /// @throws DomainError if an endpoint is dead, type is unknown, the id limit is reached,
  /// or (from, to, type) duplicates a live relation (reversed endpoints count for symmetric types).
  RelationId AddRelation(NodeId from, NodeId to, std::string type, std::string description = "") {
    const InsertRelationResult result =
        InsertRelation(RelationSlotCount(), from, to, std::move(type), std::move(description));
    if (!result) {
      throw DomainError("Graph::AddRelation: " + FormatInsertErrors(result.error()));
    }
    CheckInvariants();
    return result.value();
  }
  /// @return true if a relation with this id is Alive.
  [[nodiscard]] bool HasRelation(RelationId id) const noexcept;
  /// @throws DomainError if the relation is not alive.
  [[nodiscard]] Relation GetRelation(RelationId id) const {
    if (!HasRelation(id)) {
      throw DomainError(std::format("Graph::GetRelation non-existent Relation id={}", id));
    }
    return relations_[id];
  }
  /// @return Relation before the change, for undo.
  /// @throws DomainError if the relation is dead, the type is unknown, or (from, to, type)
  /// duplicates another live relation (reversed endpoints count for symmetric types).
  Relation ChangeRelation(RelationId id, const std::string& type, const std::string& description);
  /// @return Id of the live relation matching from, to, and type, or std::nullopt if none.
  /// For symmetric types a reversed live edge (to, from) also matches (stored direction kept).
  /// @throws DomainError if an endpoint is dead or the type is unknown.
  std::optional<RelationId> ResolveRelationId(NodeId from, NodeId to,
                                              const std::string& type) const;
  /// @return Previous position.
  /// @throws DomainError if the node is dead or the position is non-finite.
  Position MoveNode(NodeId id, Position pos);

  /// Deletes a set of nodes and relations as one undo step, including incident relations.
  /// @return All deleted relation ids as a set, both explicit and cascaded.
  /// @throws DomainError if any requested entity is dead or unknown; nothing is deleted then.
  std::set<RelationId> Delete(const std::set<NodeId>& node_ids,
                              const std::set<RelationId>& rel_ids);
  /// @see Delete(node_ids, rel_ids)
  std::set<RelationId> DeleteNodes(const std::set<NodeId>& ids) {
    return Delete(ids, {});
  }
  /// @see Delete(node_ids, rel_ids)
  void DeleteRelations(const std::set<RelationId>& ids) {
    (void)Delete({}, ids);
  }

  /// Restores soft-deleted nodes and relations as one undo step; restores nodes before relations.
  /// Every id must be Restorable; a relation endpoint must already be alive or listed in node_ids.
  /// @throws DomainError if any id or relation endpoint violates these rules, or restoring would
  /// create a duplicate (from, to, type); nothing is restored then.
  void Restore(const std::set<NodeId>& node_ids, const std::set<RelationId>& rel_ids);
  /// @see Restore(node_ids, rel_ids)
  void RestoreNodes(const std::set<NodeId>& ids) {
    Restore(ids, {});
  }
  /// @see Restore(node_ids, rel_ids)
  void RestoreRelations(const std::set<RelationId>& ids) {
    Restore({}, ids);
  }

  /// Visits live nodes in ascending id order passing (id, node); returning false stops iteration.
  /// @pre The callback does not mutate this Graph.
  template <LiveNodeCallback Fn>
  void ForEachLiveNode(Fn&& fn) const {         // NOLINT(cppcoreguidelines-missing-std-forward)
    const NodeId slot_count = NodeSlotCount();  // not "slots": Qt macro
    for (NodeId i = 0; i < slot_count; ++i) {
      if (HasNode(i) && !fn(i, nodes_[i])) {
        return;
      }
    }
  }
  /// Visits each live relation once passing (id, relation); returning false stops iteration.
  /// @pre The callback does not mutate this Graph.
  template <LiveRelationCallback Fn>
  void ForEachLiveRelation(Fn&& fn) const {  // NOLINT(cppcoreguidelines-missing-std-forward)
    const RelationId slot_count = RelationSlotCount();
    for (RelationId i = 0; i < slot_count; ++i) {
      if (HasRelation(i) && !fn(i, relations_[i])) {
        return;
      }
    }
  }

  /// Builds a graph from a snapshot; cross-entity invariants are checked by the insertions.
  /// @return Populated Graph on success, or GraphFromSnapshotError with ontology and
  /// entity errors collected in one pass (no fail-fast between ontology and entities).
  ///         If ontology is invalid, returns its OntologyError items without node/relation checks.
  static FromSnapshotResult FromSnapshot(const GraphSnapshot& src);
  /// @return Persistent snapshot of ontology and Alive entities (Restorable/Dead excluded).
  GraphSnapshot ToSnapshot() const;

  /// Compares complete session state, ignoring incidence-list order and empty access_ entries.
  [[nodiscard]] bool SessionEqual(const Graph& other) const;

 private:
  /// Gaps below id become Dead placeholders via resize; nothing is mutated on failure.
  /// @return Inserted node id, or InsertErrors on id limit, occupied slot, unknown type, invalid
  /// size, or non-finite position.
  InsertNodeResult InsertNode(NodeId id, std::string title, std::string type,
                              std::string description, double size, Position position);
  /// Nothing is mutated on failure.
  /// @return Inserted relation id, or InsertErrors on id limit, occupied slot, unknown type, dead
  /// endpoint, or duplicate (from, to, type) tuple (reversed endpoints count for symmetric types).
  InsertRelationResult InsertRelation(RelationId id, NodeId from, NodeId to, std::string type,
                                      std::string description);
  /// Non-throwing relation deletion after validation by Delete (asserts Alive ids).
  void EraseRelations(const std::set<RelationId>& unique_ids);
  /// Checks that all rel_ids are Restorable, endpoints live/listed, and no duplicate against
  /// live relations or within the batch (mirrors count for symmetric types).
  static std::string FormatInsertErrors(const InsertErrors& errors);

  void ValidateRestoreRelations(const std::set<NodeId>& node_ids,
                                const std::set<RelationId>& rel_ids) const;
  /// @return true if an Alive relation matches (from, to, type) and id != ignore_id; for
  /// symmetric types reversed endpoints (to, from) match too. Non-throwing lookup.
  bool HasConflictingRelation(NodeId from, NodeId to, const std::string& type,
                              std::optional<RelationId> ignore_id) const;
  /// Debug-only check of sizes, LifeState slots, access_ and unique relation tuples (skips
  /// on bad_alloc so post-apply checks stay noexcept). Inline no-op in NDEBUG builds.
  void CheckInvariants() const noexcept {
#ifndef NDEBUG
    CheckNodeSlots();
    CheckAccessEntries();
    CheckLiveRelationsInAccess();
    CheckUniqueLiveRelationTuples();
#endif
  }
#ifndef NDEBUG
  void CheckNodeSlots() const noexcept;
  void CheckAccessEntries() const noexcept;
  void CheckLiveRelationsInAccess() const noexcept;
  void CheckUniqueLiveRelationTuples() const noexcept;
#endif
  /// Pre-allocates capacity before mutation to preserve the strong exception guarantee.
  void ReserveNode(NodeId needed);
  void ReserveRelation(RelationId needed);
  void ReserveAccess(NodeId from, NodeId to);
  Ontology ontology_;

  std::vector<LifeState> node_states_;
  std::vector<LifeState> relation_states_;

  /// Live entity types exist in the ontology; live relation endpoints are live nodes.
  std::vector<Node> nodes_;
  std::vector<Relation> relations_;

  /// Ordered sparse index of live incident relations for deterministic traversal.
  /// Each endpoint lists an id once; self-loops appear once. Isolated nodes may have no entry;
  /// node_states_ alone defines node liveness.
  std::map<NodeId, std::vector<RelationId>> access_;

  std::vector<Position> positions_;

  static constexpr std::uint64_t kMaxEntities = 1000000;
};

}  // namespace ravel

#endif  // RAVEL_CORE_INCLUDE_GRAPH_HPP_
