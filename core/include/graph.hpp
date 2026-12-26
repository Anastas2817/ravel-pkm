#ifndef RAVEL_CORE_INCLUDE_GRAPH_HPP_
#define RAVEL_CORE_INCLUDE_GRAPH_HPP_

#include "ontology.hpp"
#include "validation.hpp"

#include <concepts>
#include <cstdint>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace ravel {

using NodeId = std::uint64_t;
using RelationId = std::uint64_t;

/// Plain node data; Graph enforces domain invariants.
struct Node {
  bool operator==(const Node&) const = default;

  NodeId id = 0;
  std::string title;
  std::string type;
  std::string description{};  // NOLINT(readability-redundant-member-init): GCC warning parity.
  double size = 1;
};

template <typename Fn>
concept LiveNodeCallback = std::invocable<Fn&, const Node&> &&
                           std::convertible_to<std::invoke_result_t<Fn&, const Node&>, bool>;

/// Plain relation data; Graph enforces domain invariants.
struct Relation {
  bool operator==(const Relation&) const = default;

  RelationId id = 0;
  NodeId from = 0;
  NodeId to = 0;
  std::string type;
  std::string description{};  // NOLINT(readability-redundant-member-init): GCC warning parity.
};

template <typename Fn>
concept LiveRelationCallback =
    std::invocable<Fn&, const Relation&> &&
    std::convertible_to<std::invoke_result_t<Fn&, const Relation&>, bool>;

/// Scene coordinates; Graph rejects non-finite values.
struct Position {
  double x_;
  double y_;

  bool operator==(const Position&) const = default;
};

enum class LifeState : std::uint8_t {
  Dead,        ///< Historical snapshot gap; cannot be restored.
  Restorable,  ///< Soft-deleted in this session.
  Alive        ///< Present in the graph.
};

/// Owns the knowledge map and enforces its cross-entity invariants.
class Graph {
 public:
  [[nodiscard]] NodeId next_id_node() const noexcept {
    return next_id_node_;
  }
  [[nodiscard]] NodeId next_id_relation() const noexcept {
    return next_id_relation_;
  }

  /// @return Small node type dictionary by value (independent copy); copying is cheap.
  [[nodiscard]] NodeTypes ontology_node() const {
    return ontology_.ontology_node();
  }
  /// @return Small relation type dictionary by value (independent copy); copying is cheap.
  [[nodiscard]] RelationTypes ontology_relation() const {
    return ontology_.ontology_relation();
  }
  /// @throws DomainError if the name exists or a color is invalid.
  void AddNodeType(std::string name, std::string color, Shape shape, std::string frame_color) {
    ontology_.AddNodeType(std::move(name), std::move(color), shape, std::move(frame_color));
  }
  /// @throws DomainError if the name exists or the color is invalid.
  void AddRelationType(std::string name, std::string color, Arrow arrow, bool symmetric,
                       bool transitive) {
    ontology_.AddRelationType(std::move(name), std::move(color), arrow, symmetric, transitive);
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
      throw DomainError("Graph::GetNode non-existent Node");
    }
    return nodes_[id];
  }
  /// @throws DomainError if the node is not alive.
  [[nodiscard]] std::optional<Position> GetPosition(NodeId id) const {
    if (!HasNode(id)) {
      throw DomainError("Graph::GetPosition non-existent Node");
    }
    return positions_[id];
  }
  /// @return Id of the new node.
  /// @throws DomainError if the type is unknown, size is invalid, or the id limit is
  /// reached.
  NodeId AddNode(std::string title, std::string type, std::string description = "",
                 double size = 1);
  [[nodiscard]] bool HasNode(NodeId id) const noexcept;
  /// @return Node before the change, for undo.
  /// @throws DomainError if the node is dead, type is unknown, or size is invalid.
  Node ChangeNode(NodeId id, const std::string& title, const std::string& type,
                  const std::string& description, double size);
  /// @return Id of the new relation.
  /// @throws DomainError if an endpoint is dead, type is unknown, or the id limit is
  /// reached.
  RelationId AddRelation(NodeId from, NodeId to, std::string type, std::string description = "");
  [[nodiscard]] bool HasRelation(RelationId id) const noexcept;
  /// @throws DomainError if the relation is not alive.
  [[nodiscard]] Relation GetRelation(RelationId id) const {
    if (!HasRelation(id)) {
      throw DomainError("Graph::GetRelation non-existent Relation");
    }
    return relations_[id];
  }
  /// @return Relation before the change, for undo.
  /// @throws DomainError if the relation is dead or the type is unknown.
  Relation ChangeRelation(RelationId id, const std::string& type, const std::string& description);
  /// @return Id of the live relation matching from, to, and type, or std::nullopt if none.
  /// @throws DomainError if an endpoint is dead or the type is unknown.
  std::optional<RelationId> ResolveRelationId(NodeId from, NodeId to,
                                              const std::string& type) const;
  /// @return Previous position, or std::nullopt if none was set.
  /// @throws DomainError if the node is dead or the position is non-finite.
  std::optional<Position> MoveNode(NodeId id, Position pos);

  /// Deletes a selection as one undo step, including relations incident to deleted nodes.
  /// Duplicate ids are accepted; ids already dead are rejected.
  /// @return All deleted relation ids, both explicit and cascaded.
  /// @throws DomainError if any requested entity is already dead.
  std::vector<RelationId> Delete(const std::vector<NodeId>& node_ids,
                                 const std::vector<RelationId>& rel_ids);
  std::vector<RelationId> DeleteNodes(const std::vector<NodeId>& ids) {
    return Delete(ids, {});
  }
  void DeleteRelations(const std::vector<RelationId>& ids) {
    (void)Delete({}, ids);
  }

  /// Restores soft-deleted nodes during undo; call before RestoreRelations.
  /// @pre Every id is Restorable. Violations are debug assertions.
  void RestoreNodes(std::vector<NodeId> ids);
  /// Restores soft-deleted relations during undo.
  /// @pre Every id is Restorable and both endpoints are alive. Violations are debug assertions.
  void RestoreRelations(std::vector<RelationId> ids);

  /// Visits live nodes in ascending id order; returning false stops iteration.
  /// @pre The callback does not mutate this Graph.
  template <LiveNodeCallback Fn>
  void ForEachLiveNode(Fn&& fn) const {  // NOLINT(cppcoreguidelines-missing-std-forward)
    for (NodeId i = 0; i < next_id_node_; ++i) {
      if (HasNode(i) && !fn(nodes_[i])) {
        return;
      }
    }
  }
  /// Visits each live relation once in ascending id order; returning false stops iteration.
  /// @pre The callback does not mutate this Graph.
  template <LiveRelationCallback Fn>
  void ForEachLiveRelation(Fn&& fn) const {  // NOLINT(cppcoreguidelines-missing-std-forward)
    for (RelationId i = 0; i < next_id_relation_; ++i) {
      if (HasRelation(i) && !fn(relations_[i])) {
        return;
      }
    }
  }

  /// @throws std::runtime_error if the snapshot violates graph or ontology invariants.
  static Graph FromSnapshot(const GraphSnapshot& src);
  GraphSnapshot ToSnapshot() const;

  /// Compares complete session state, ignoring incidence-list order.
  [[nodiscard]] bool SessionEqual(const Graph& other) const;

 private:
  /// Applies relation deletion after validation by Delete.
  void EraseRelations(const std::set<RelationId>& unique_ids);
  void AssertSynced() const;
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

  std::vector<std::optional<Position>> positions_;

  /// Next unused ids; ids are never reused.
  NodeId next_id_node_ = 0;
  RelationId next_id_relation_ = 0;

  static constexpr std::uint64_t kMaxEntities = 1000000;
};

}  // namespace ravel

#endif  // RAVEL_CORE_INCLUDE_GRAPH_HPP_
