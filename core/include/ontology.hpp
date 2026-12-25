#ifndef RAVEL_CORE_INCLUDE_ONTOLOGY_HPP_
#define RAVEL_CORE_INCLUDE_ONTOLOGY_HPP_

#include "validation.hpp"

#include <map>
#include <stdexcept>
#include <string>
#include <utility>

namespace ravel {

class NodeType {  // DTO
 public:
  NodeType(std::string color, std::string shape, std::string frame_color)
      : color_(IsValidHexColor(color)
                   ? std::move(color)
                   : throw std::invalid_argument("NodeType::NodeType non-valid color")),
        shape_(IsValidShape(shape)
                   ? std::move(shape)
                   : throw std::invalid_argument("NodeType::NodeType non-valid shape")),
        frame_color_(
            IsValidHexColor(frame_color)
                ? std::move(frame_color)
                : throw std::invalid_argument("NodeType::NodeType non-valid frame_color")) {
  }

  [[nodiscard]] const std::string& color() const noexcept {
    return color_;
  }
  [[nodiscard]] const std::string& shape() const noexcept {
    return shape_;
  }
  [[nodiscard]] const std::string& frame_color() const noexcept {
    return frame_color_;
  }
  bool operator==(const NodeType& other) const = default;

 private:
  std::string color_ = "#000000";
  std::string shape_ = "rect";
  std::string frame_color_ = "#000000";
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

class Ontology {
 public:
  bool operator==(const Ontology&) const noexcept = default;

  [[nodiscard]] const std::map<std::string, NodeType>& ontology_node() const noexcept {
    return ontology_node_;
  }
  [[nodiscard]] const std::map<std::string, RelationType>& ontology_relation() const noexcept {
    return ontology_relation_;
  }

  void FromSnapshot(std::map<std::string, NodeType> ontology_node,
                    std::map<std::string, RelationType> ontology_relation) {
    ontology_node_ = std::move(ontology_node);
    ontology_relation_ = std::move(ontology_relation);
  }

  void AddNodeType(std::string name, std::string color, std::string shape,
                   std::string frame_color) {
    if (ontology_node_.contains(name)) {
      throw std::invalid_argument("Ontology::AddNodeType NodeType already exists");
    }
    ontology_node_.try_emplace(
        std::move(name), NodeType(std::move(color), std::move(shape), std::move(frame_color)));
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
  std::map<std::string, NodeType> ontology_node_;
  std::map<std::string, RelationType> ontology_relation_;
};

}  // namespace ravel

#endif  // RAVEL_CORE_INCLUDE_ONTOLOGY_HPP_
