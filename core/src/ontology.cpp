#include "ontology.hpp"

#include <stdexcept>
#include <utility>

namespace ravel {

Ontology Ontology::FromSnapshot(const NodeTypeSnapshots& ontology_node,
                                const RelationTypeSnapshots& ontology_relation) {
  Ontology o;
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
  try {
    for (const auto& [name, type] : ontology_relation) {
      if (!IsValidHexColor(type.color)) {
        throw std::runtime_error("Ontology::FromSnapshot invalid relation type color");
      }
      o.ontology_relation_.try_emplace(name, RelationType{type.color, ArrowFromString(type.arrow),
                                                          type.symmetric, type.transitive});
    }
  } catch (const std::out_of_range&) {
    throw std::runtime_error("Ontology::FromSnapshot invalid relation type arrow");
  }
  return o;
}

void Ontology::AddNodeType(std::string name, std::string color, Shape shape,
                           std::string frame_color) {
  if (ontology_node_.contains(name)) {
    throw std::invalid_argument("Ontology::AddNodeType NodeType already exists");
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

void Ontology::AddRelationType(std::string name, std::string color, Arrow arrow, bool symmetric,
                               bool transitive) {
  if (ontology_relation_.contains(name)) {
    throw std::invalid_argument("Ontology::AddRelationType RelationType already exists");
  }
  if (!IsValidHexColor(color)) {
    throw std::invalid_argument("Ontology::AddRelationType non-valid color");
  }
  ontology_relation_.try_emplace(std::move(name),
                                 RelationType(std::move(color), arrow, symmetric, transitive));
}

}  // namespace ravel
