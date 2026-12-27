#include "ontology.hpp"

#include <algorithm>
#include <ranges>
#include <stdexcept>
#include <utility>

namespace ravel {

namespace {

[[nodiscard]] constexpr bool IsHexDigit(char c) noexcept {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
[[nodiscard]] constexpr bool IsHexColor(std::string_view color) noexcept {
  return color.size() == 7 && color[0] == '#' &&
         std::all_of(color.begin() + 1, color.end(), IsHexDigit);
}

}  // namespace

Ontology Ontology::FromSnapshot(const NodeTypeSnapshots& ontology_node,
                                const RelationTypeSnapshots& ontology_relation) {
  Ontology o;
  try {
    for (const auto& [name, type] : ontology_node) {
      if (!IsHexColor(type.color) || !IsHexColor(type.frame_color)) {
        throw std::runtime_error("Ontology::FromSnapshot invalid node type color");
      }
      o.ontology_node_.try_emplace(name,
                                   NodeType{type.color, ParseShape(type.shape), type.frame_color});
    }
  } catch (const DomainError&) {
    throw std::runtime_error("Ontology::FromSnapshot invalid node type shape");
  }
  try {
    for (const auto& [name, type] : ontology_relation) {
      if (!IsHexColor(type.color)) {
        throw std::runtime_error("Ontology::FromSnapshot invalid relation type color");
      }
      o.ontology_relation_.try_emplace(
          name, RelationType{type.color, ParseArrow(type.arrow), type.symmetric, type.transitive});
    }
  } catch (const DomainError&) {
    throw std::runtime_error("Ontology::FromSnapshot invalid relation type arrow");
  }
  return o;
}

void Ontology::AddNodeType(std::string name, std::string color, Shape shape,
                           std::string frame_color) {
  if (ontology_node_.contains(name)) {
    throw DomainError("Ontology::AddNodeType name already exists");
  }
  if (!IsHexColor(color)) {
    throw DomainError("Ontology::AddNodeType unknown color");
  }
  if (!IsHexColor(frame_color)) {
    throw DomainError("Ontology::AddNodeType unknown frame_color");
  }
  for (const NodeType& type : ontology_node_ | std::views::as_const | std::views::values) {
    if (type.color == color && type.shape == shape && type.frame_color == frame_color) {
      throw DomainError("Ontology::AddNodeType visually identical");
    }
  }

  ontology_node_.try_emplace(std::move(name),
                             NodeType(std::move(color), shape, std::move(frame_color)));
}

void Ontology::AddRelationType(std::string name, std::string color, Arrow arrow, bool symmetric,
                               bool transitive) {
  if (ontology_relation_.contains(name)) {
    throw DomainError("Ontology::AddRelationType name already exists");
  }
  if (!IsHexColor(color)) {
    throw DomainError("Ontology::AddRelationType non-valid color");
  }
  for (const RelationType& type : ontology_relation_ | std::views::as_const | std::views::values) {
    if (type.color == color && type.arrow == arrow) {
      throw DomainError("Ontology::AddRelationType visually identical");
    }
  }

  ontology_relation_.try_emplace(std::move(name),
                                 RelationType(std::move(color), arrow, symmetric, transitive));
}

}  // namespace ravel
