#ifndef RAVEL_CORE_INCLUDE_ONTOLOGY_HPP_
#define RAVEL_CORE_INCLUDE_ONTOLOGY_HPP_

#include "domain_error.hpp"
#include "graphsnapshot.hpp"
#include "types.hpp"

#include <map>
#include <string>

namespace ravel {

struct NodeType {  // DTO
  bool operator==(const NodeType& other) const = default;

  std::string color = "#000000";
  Shape shape = Shape::rect;
  std::string frame_color = "#000000";
};

struct RelationType {  // DTO
  bool operator==(const RelationType& other) const = default;

  std::string color = "#000000";
  Arrow arrow = Arrow::solid;
  bool symmetric = false;
  bool transitive = false;
};

using NodeTypes = std::map<std::string, NodeType>;
using RelationTypes = std::map<std::string, RelationType>;

class Ontology {
 public:
  bool operator==(const Ontology&) const noexcept = default;

  [[nodiscard]] NodeTypes ontology_node() const {
    return ontology_node_;
  }
  [[nodiscard]] RelationTypes ontology_relation() const {
    return ontology_relation_;
  }

  [[nodiscard]] static Ontology FromSnapshot(const NodeTypeSnapshots& ontology_node,
                                             const RelationTypeSnapshots& ontology_relation);

  /// @throws DomainError if the name exists, a color is invalid, or shape is not a Shape value.
  void AddNodeType(std::string name, std::string color, Shape shape, std::string frame_color);
  /// @throws DomainError if the name exists, color is invalid, or arrow is not an Arrow value.
  void AddRelationType(std::string name, std::string color, Arrow arrow, bool symmetric,
                       bool transitive);
  [[nodiscard]] NodeType ResolveNode(const std::string& name) const {
    const auto it = ontology_node_.find(name);
    if (it == ontology_node_.end()) {
      throw DomainError("Ontology::ResolveNode unknown name: " + name);
    }
    return it->second;
  }

  [[nodiscard]] RelationType ResolveRelation(const std::string& name) const {
    const auto it = ontology_relation_.find(name);
    if (it == ontology_relation_.end()) {
      throw DomainError("Ontology::ResolveRelation unknown name: " + name);
    }
    return it->second;
  }

  [[nodiscard]] bool HasNodeType(const std::string& name) const {
    return ontology_node_.contains(name);
  }
  [[nodiscard]] bool HasRelationType(const std::string& name) const {
    return ontology_relation_.contains(name);
  }

 private:
  NodeTypes ontology_node_;
  RelationTypes ontology_relation_;
};

}  // namespace ravel

#endif  // RAVEL_CORE_INCLUDE_ONTOLOGY_HPP_
