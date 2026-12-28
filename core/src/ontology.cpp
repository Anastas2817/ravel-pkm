#include "ontology.hpp"

#include <algorithm>
#include <format>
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
// Precondition: IsHexColor(color). Canonical case makes string == compare RGB values.
void CanonicalizeHexColor(std::string& color) noexcept {
  for (char& c : color) {
    if (c >= 'a' && c <= 'f') {
      c = static_cast<char>(c - 'a' + 'A');
    }
  }
}

}  // namespace

Ontology Ontology::FromSnapshot(const NodeTypeSnapshots& ontology_node,
                                const RelationTypeSnapshots& ontology_relation) {
  Ontology o;
  try {
    for (const auto& [name, type] : ontology_node) {
      o.AddNodeType(name, type.color, ParseShape(type.shape), type.frame_color);
    }
    for (const auto& [name, type] : ontology_relation) {
      o.AddRelationType(name, type.color, ParseArrow(type.arrow), type.symmetric, type.transitive);
    }
  } catch (const DomainError& e) {
    throw std::runtime_error("Ontology::FromSnapshot: " + std::string(e.what()));
  }
  return o;
}

void Ontology::AddNodeType(std::string name, std::string color, Shape shape,
                           std::string frame_color) {
  if (ontology_node_.contains(name)) {
    throw DomainError(std::format("Ontology::AddNodeType name '{}' already exists", name));
  }
  if (!IsHexColor(color)) {
    throw DomainError(std::format(
        "Ontology::AddNodeType name='{}' invalid color '{}' (expected #RRGGBB)", name, color));
  }
  if (!IsHexColor(frame_color)) {
    throw DomainError(
        std::format("Ontology::AddNodeType name='{}' invalid frame_color '{}' (expected #RRGGBB)",
                    name, frame_color));
  }
  std::string shape_name;
  try {
    shape_name = ToString(shape);
  } catch (const std::logic_error&) {
    throw DomainError(std::format("Ontology::AddNodeType name='{}' invalid shape value {}", name,
                                  static_cast<int>(shape)));
  }
  CanonicalizeHexColor(color);
  CanonicalizeHexColor(frame_color);
  for (const auto& [existing_name, type] : ontology_node_) {
    if (type.color == color && type.shape == shape && type.frame_color == frame_color) {
      throw DomainError(std::format(
          "Ontology::AddNodeType name='{}' visually identical to existing NodeType '{}' "
          "(color='{}', shape='{}', frame_color='{}')",
          name, existing_name, color, shape_name, frame_color));
    }
  }

  ontology_node_.try_emplace(std::move(name),
                             NodeType(std::move(color), shape, std::move(frame_color)));
}

void Ontology::AddRelationType(std::string name, std::string color, Arrow arrow, bool symmetric,
                               bool transitive) {
  if (ontology_relation_.contains(name)) {
    throw DomainError(std::format("Ontology::AddRelationType name '{}' already exists", name));
  }
  if (!IsHexColor(color)) {
    throw DomainError(std::format(
        "Ontology::AddRelationType name='{}' invalid color '{}' (expected #RRGGBB)", name, color));
  }
  std::string arrow_name;
  try {
    arrow_name = ToString(arrow);
  } catch (const std::logic_error&) {
    throw DomainError(std::format("Ontology::AddRelationType name='{}' invalid arrow value {}",
                                  name, static_cast<int>(arrow)));
  }
  CanonicalizeHexColor(color);
  for (const auto& [existing_name, type] : ontology_relation_) {
    if (type.color == color && type.arrow == arrow && type.symmetric == symmetric) {
      throw DomainError(std::format(
          "Ontology::AddRelationType name='{}' visually identical to existing RelationType '{}' "
          "(color='{}', arrow='{}', symmetric={})",
          name, existing_name, color, arrow_name, symmetric));
    }
  }

  ontology_relation_.try_emplace(std::move(name),
                                 RelationType(std::move(color), arrow, symmetric, transitive));
}

}  // namespace ravel
