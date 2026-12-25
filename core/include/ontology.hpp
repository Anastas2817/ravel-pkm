#ifndef RAVEL_CORE_INCLUDE_ONTOLOGY_HPP_
#define RAVEL_CORE_INCLUDE_ONTOLOGY_HPP_

#include "types.hpp"
#include "validation.hpp"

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

  [[nodiscard]] const NodeTypes& ontology_node() const noexcept {
    return ontology_node_;
  }
  [[nodiscard]] const RelationTypes& ontology_relation() const noexcept {
    return ontology_relation_;
  }

  [[nodiscard]] static Ontology FromSnapshot(const NodeTypeSnapshots& ontology_node,
                                             const RelationTypeSnapshots& ontology_relation);

  void AddNodeType(std::string name, std::string color, Shape shape, std::string frame_color);
  void AddRelationType(std::string name, std::string color, Arrow arrow, bool symmetric,
                       bool transitive);
  [[nodiscard]] const NodeType& ResolveNode(const std::string& name) const {
    if (!ontology_node_.contains(name)) {
      throw DomainError("Ontology::ResolveNode unknown name");
    }
    return ontology_node_.at(name);
  }
  [[nodiscard]] const RelationType& ResolveRelation(const std::string& name) const {
    if (!ontology_relation_.contains(name)) {
      throw DomainError("Ontology::ResolveRelation unknown name");
    }
    return ontology_relation_.at(name);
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
