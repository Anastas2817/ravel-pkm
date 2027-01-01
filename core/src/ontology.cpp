#include "ontology.hpp"

#include <algorithm>
#include <format>
#include <optional>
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

std::expected<Ontology, OntologyFromSnapshotError> Ontology::FromSnapshot(
    const NodeTypeSnapshots& ontology_node, const RelationTypeSnapshots& ontology_relation) {
  Ontology o;
  OntologyErrors errors;
  for (const auto& [name, type] : ontology_node) {
    const auto shape = TryParseShape(type.shape);
    if (!shape) {
      errors.push_back({OntologyErrorCode::InvalidShape,
                        std::format("name='{}' unknown shape '{}'", name, type.shape),
                        std::vector<OntologyErrorArg>{name, type.shape}});
      continue;
    }
    if (auto res = o.InsertNodeType(name, type.color, *shape, type.frame_color); !res) {
      errors.insert(errors.end(), res.error().begin(), res.error().end());
    }
  }
  for (const auto& [name, type] : ontology_relation) {
    const auto arrow = TryParseArrow(type.arrow);
    if (!arrow) {
      errors.push_back({OntologyErrorCode::InvalidArrow,
                        std::format("name='{}' unknown arrow '{}'", name, type.arrow),
                        std::vector<OntologyErrorArg>{name, type.arrow}});
      continue;
    }
    if (auto res = o.InsertRelationType(name, type.color, *arrow, type.symmetric, type.transitive);
        !res) {
      errors.insert(errors.end(), res.error().begin(), res.error().end());
    }
  }
  if (!errors.empty()) {
    return std::unexpected(OntologyFromSnapshotError{std::move(o), std::move(errors)});
  }
  return o;
}

void Ontology::AddNodeType(std::string name, std::string color, Shape shape,
                           std::string frame_color) {
  if (auto res = InsertNodeType(std::move(name), std::move(color), shape, std::move(frame_color));
      !res) {
    throw DomainError("Ontology::AddNodeType: " + FormatOntologyErrors(res.error()));
  }
}

void Ontology::AddRelationType(std::string name, std::string color, Arrow arrow, bool symmetric,
                               bool transitive) {
  if (auto res =
          InsertRelationType(std::move(name), std::move(color), arrow, symmetric, transitive);
      !res) {
    throw DomainError("Ontology::AddRelationType: " + FormatOntologyErrors(res.error()));
  }
}

std::expected<void, OntologyErrors> Ontology::InsertNodeType(std::string name, std::string color,
                                                             Shape shape, std::string frame_color) {
  OntologyErrors errors;
  if (ontology_node_.contains(name)) {
    errors.push_back({OntologyErrorCode::NameAlreadyExists,
                      std::format("name '{}' already exists", name),
                      std::vector<OntologyErrorArg>{name}});
  }
  const bool color_ok = IsHexColor(color);
  const bool frame_ok = IsHexColor(frame_color);
  if (!color_ok) {
    errors.push_back({OntologyErrorCode::InvalidColor,
                      std::format("name='{}' invalid color '{}' (expected #RRGGBB)", name, color),
                      std::vector<OntologyErrorArg>{name, color}});
  }
  if (!frame_ok) {
    errors.push_back(
        {OntologyErrorCode::InvalidColor,
         std::format("name='{}' invalid frame_color '{}' (expected #RRGGBB)", name, frame_color),
         std::vector<OntologyErrorArg>{name, frame_color}});
  }

  std::string shape_name;
  try {
    shape_name = ToString(shape);
  } catch (const std::logic_error&) {
    errors.push_back(
        {OntologyErrorCode::InvalidShape,
         std::format("name='{}' invalid shape value {}", name, static_cast<int>(shape)),
         std::vector<OntologyErrorArg>{name, std::to_string(static_cast<int>(shape))}});
  }

  std::string norm_color = color;
  std::string norm_frame = frame_color;
  CanonicalizeHexColor(norm_color);
  CanonicalizeHexColor(norm_frame);
  if (!shape_name.empty() && color_ok && frame_ok) {
    for (const auto& [existing_name, type] : ontology_node_) {
      if (type.color == norm_color && type.shape == shape && type.frame_color == norm_frame) {
        errors.push_back(
            {OntologyErrorCode::VisuallyIdentical,
             std::format("name='{}' visually identical to existing NodeType '{}' (color='{}', "
                         "shape='{}', frame_color='{}')",
                         name, existing_name, norm_color, shape_name, norm_frame),
             std::vector<OntologyErrorArg>{name, existing_name, norm_color, shape_name, norm_frame,
                                           std::uint64_t{0}}});
      }
    }
  }

  if (!errors.empty()) {
    return std::unexpected(std::move(errors));
  }
  ontology_node_.try_emplace(std::move(name),
                             NodeType(std::move(norm_color), shape, std::move(norm_frame)));
  return {};
}

std::expected<void, OntologyErrors> Ontology::InsertRelationType(std::string name,
                                                                 std::string color, Arrow arrow,
                                                                 bool symmetric, bool transitive) {
  OntologyErrors errors;
  if (ontology_relation_.contains(name)) {
    errors.push_back({OntologyErrorCode::NameAlreadyExists,
                      std::format("name '{}' already exists", name),
                      std::vector<OntologyErrorArg>{name}});
  }
  const bool color_ok = IsHexColor(color);
  if (!color_ok) {
    errors.push_back({OntologyErrorCode::InvalidColor,
                      std::format("name='{}' invalid color '{}' (expected #RRGGBB)", name, color),
                      std::vector<OntologyErrorArg>{name, color}});
  }

  std::string arrow_name;
  try {
    arrow_name = ToString(arrow);
  } catch (const std::logic_error&) {
    errors.push_back(
        {OntologyErrorCode::InvalidArrow,
         std::format("name='{}' invalid arrow value {}", name, static_cast<int>(arrow)),
         std::vector<OntologyErrorArg>{name, std::to_string(static_cast<int>(arrow))}});
  }

  std::string norm_color = color;
  CanonicalizeHexColor(norm_color);
  if (!arrow_name.empty() && color_ok) {
    for (const auto& [existing_name, type] : ontology_relation_) {
      if (type.color == norm_color && type.arrow == arrow && type.symmetric == symmetric) {
        errors.push_back({OntologyErrorCode::VisuallyIdentical,
                          std::format("name='{}' visually identical to existing RelationType '{}' "
                                      "(color='{}', arrow='{}', symmetric={})",
                                      name, existing_name, norm_color, arrow_name, symmetric),
                          std::vector<OntologyErrorArg>{name, existing_name, norm_color, arrow_name,
                                                        static_cast<std::uint64_t>(symmetric),
                                                        std::uint64_t{1}}});
      }
    }
  }

  if (!errors.empty()) {
    return std::unexpected(std::move(errors));
  }
  ontology_relation_.try_emplace(std::move(name),
                                 RelationType(std::move(norm_color), arrow, symmetric, transitive));
  return {};
}

std::string Ontology::FormatOntologyErrors(const OntologyErrors& errors) {
  std::string out;
  for (const OntologyError& e : errors) {
    if (!out.empty()) {
      out += "; ";
    }
    out += e.context;
  }
  return out;
}

}  // namespace ravel
