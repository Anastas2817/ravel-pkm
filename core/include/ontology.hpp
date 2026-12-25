#ifndef RAVEL_CORE_INCLUDE_ONTOLOGY_HPP_
#define RAVEL_CORE_INCLUDE_ONTOLOGY_HPP_

#include "types.hpp"
#include "validation.hpp"

#include <map>
#include <stdexcept>
#include <string>
#include <utility>

namespace ravel {

struct NodeType {  // DTO
  bool operator==(const NodeType& other) const = default;

  std::string color = "#000000";
  Shape shape = Shape::rect;
  std::string frame_color = "#000000";
};

class RelationType {  // DTO
 public:
  RelationType(std::string color, std::string arrow, bool symmetric, bool transitive)
      : color_(IsValidHexColor(color)
                   ? std::move(color)
                   : throw std::invalid_argument("RelationType::RelationType non-valid color")),
        arrow_(IsValidArrow(arrow)
                   ? std::move(arrow)
                   : throw std::invalid_argument("RelationType::RelationType non-valid arrow")),
        symmetric_(symmetric),
        transitive_(transitive) {
  }

  [[nodiscard]] const std::string& color() const noexcept {
    return color_;
  }
  [[nodiscard]] const std::string& arrow() const noexcept {
    return arrow_;
  }
  [[nodiscard]] bool symmetric() const noexcept {
    return symmetric_;
  }
  [[nodiscard]] bool transitive() const noexcept {
    return transitive_;
  }
  bool operator==(const RelationType& other) const = default;

 private:
  std::string color_ = "#000000";
  std::string arrow_ = "solid";  // solid, dashed, dotted
  bool symmetric_ = false;
  bool transitive_ = false;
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
                                             RelationTypes ontology_relation) {
    Ontology o;
    o.ontology_relation_ = std::move(ontology_relation);
    try {
      for (const auto& [name, type] : ontology_node) {
        if (!IsValidHexColor(type.color) || !IsValidHexColor(type.frame_color)) {
          throw std::runtime_error("Ontology::FromSnapshot invalid node type color");
        }
        o.ontology_node_.try_emplace(
            name, NodeType{type.color, ShapeFromString(type.shape), type.frame_color});
      }
    } catch (const std::out_of_range&) {
      throw std::runtime_error("Ontology::FromSnapshot invalid node type shape");
    }
    return o;
  }

  void AddNodeType(std::string name, std::string color, Shape shape, std::string frame_color) {
    if (ontology_node_.contains(name)) {
      throw std::invalid_argument("Ontology::AddNodeType NodeType already exists");
    }
    if (!IsValidShape(shape)) {
      throw std::invalid_argument("Ontology::AddNodeType unknown shape");
    }
    if (!IsValidHexColor(color)) {
      throw std::invalid_argument("Ontology::AddNodeType unknown color");
    }
    if (!IsValidHexColor(frame_color)) {
      throw std::invalid_argument("Ontology::AddNodeType unknown frame_color");
    }
    ontology_node_.try_emplace(std::move(name),
                               NodeType(std::move(color), shape, std::move(frame_color)));
  }
  void AddRelationType(std::string name, std::string color, std::string arrow, bool symmetric,
                       bool transitive) {
    if (ontology_relation_.contains(name)) {
      throw std::invalid_argument("Ontology::AddRelationType RelationType already exists");
    }
    ontology_relation_.try_emplace(
        std::move(name), RelationType(std::move(color), std::move(arrow), symmetric, transitive));
  }
  [[nodiscard]] const NodeType& ResolveNode(const std::string& name) const {
    return ontology_node_.at(name);
  }
  [[nodiscard]] const RelationType& ResolveRelation(const std::string& name) const {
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
