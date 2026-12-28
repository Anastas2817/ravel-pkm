#ifndef RAVEL_CORE_INCLUDE_ONTOLOGY_HPP_
#define RAVEL_CORE_INCLUDE_ONTOLOGY_HPP_

#include "domain_error.hpp"
#include "graphsnapshot.hpp"
#include "types.hpp"

#include <map>
#include <string>

namespace ravel {

/// Visual attributes of a node type; color and frame_color are uppercase "#RRGGBB".
struct NodeType {
  bool operator==(const NodeType& other) const = default;

  std::string color = "#000000";
  Shape shape = Shape::rect;
  std::string frame_color = "#000000";
};

/// Visual attributes of a relation type; color is uppercase "#RRGGBB".
struct RelationType {
  bool operator==(const RelationType& other) const = default;

  std::string color = "#000000";
  Arrow arrow = Arrow::solid;
  bool symmetric = false;
  bool transitive = false;
};

using NodeTypes = std::map<std::string, NodeType>;
using RelationTypes = std::map<std::string, RelationType>;

/// Registry of node and relation types; rejects visually indistinguishable types.
class Ontology {
 public:
  bool operator==(const Ontology&) const noexcept = default;

  /// @return Independent copy of the node type dictionary (small, cheap to copy).
  [[nodiscard]] NodeTypes ontology_node() const {
    return ontology_node_;
  }
  /// @return Independent copy of the relation type dictionary (small, cheap to copy).
  [[nodiscard]] RelationTypes ontology_relation() const {
    return ontology_relation_;
  }

  /// @throws std::runtime_error if any snapshot type is invalid (wraps DomainError).
  [[nodiscard]] static Ontology FromSnapshot(const NodeTypeSnapshots& ontology_node,
                                             const RelationTypeSnapshots& ontology_relation);

  /// @throws DomainError if the name exists, a color is invalid, or shape is not a Shape value.
  void AddNodeType(std::string name, std::string color, Shape shape, std::string frame_color);
  /// @throws DomainError if the name exists, color is invalid, or arrow is not an Arrow value.
  void AddRelationType(std::string name, std::string color, Arrow arrow, bool symmetric,
                       bool transitive);
  /// @return Copy of the node type.
  /// @throws DomainError if the name is unknown.
  [[nodiscard]] NodeType ResolveNode(const std::string& name) const {
    const auto it = ontology_node_.find(name);
    if (it == ontology_node_.end()) {
      throw DomainError("Ontology::ResolveNode unknown name: " + name);
    }
    return it->second;
  }

  /// @return Copy of the relation type.
  /// @throws DomainError if the name is unknown.
  [[nodiscard]] RelationType ResolveRelation(const std::string& name) const {
    const auto it = ontology_relation_.find(name);
    if (it == ontology_relation_.end()) {
      throw DomainError("Ontology::ResolveRelation unknown name: " + name);
    }
    return it->second;
  }

  /// @return true if a node type with this name is registered.
  [[nodiscard]] bool HasNodeType(const std::string& name) const {
    return ontology_node_.contains(name);
  }
  /// @return true if a relation type with this name is registered.
  [[nodiscard]] bool HasRelationType(const std::string& name) const {
    return ontology_relation_.contains(name);
  }

 private:
  NodeTypes ontology_node_;
  RelationTypes ontology_relation_;
};

}  // namespace ravel

#endif  // RAVEL_CORE_INCLUDE_ONTOLOGY_HPP_
