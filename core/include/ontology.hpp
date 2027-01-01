#ifndef RAVEL_CORE_INCLUDE_ONTOLOGY_HPP_
#define RAVEL_CORE_INCLUDE_ONTOLOGY_HPP_

#include "domain_error.hpp"
#include "graphsnapshot.hpp"
#include "types.hpp"

#include <cstdint>
#include <expected>
#include <map>
#include <string>
#include <variant>
#include <vector>

namespace ravel {

/// Failure category reported while building an Ontology from a snapshot.
enum class OntologyErrorCode : std::uint8_t {
  NameAlreadyExists,
  InvalidColor,
  InvalidShape,
  InvalidArrow,
  VisuallyIdenticalNode,
  VisuallyIdenticalRelation
};

/// One ontology validation failure; context is for DomainError text, args for UI.
/// args by code: NameAlreadyExists(name); InvalidColor(name,color);
/// InvalidShape/InvalidArrow(name,value);
/// VisuallyIdenticalNode(name,existing,color,shape,frame_color);
/// VisuallyIdenticalRelation(name,existing,color,arrow,symmetric_0_or_1).
/// Structured argument of an OntologyError: uint64 (flags) or string only.
using OntologyErrorArg = std::variant<std::uint64_t, std::string>;

struct OntologyError {
  OntologyErrorCode code;
  std::string context;
  std::vector<OntologyErrorArg> args;
};

using OntologyErrors = std::vector<OntologyError>;

struct OntologyFromSnapshotError;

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

  /// Builds an ontology or collects one error per invalid type (bad_alloc is not caught).
  /// Invalid types are skipped, so later types are still validated; on failure the partial
  /// dictionary of valid types is returned inside OntologyFromSnapshotError::partial.
  [[nodiscard]] static std::expected<Ontology, OntologyFromSnapshotError> FromSnapshot(
      const NodeTypeSnapshots& ontology_node, const RelationTypeSnapshots& ontology_relation);

  /// Delegate over InsertNodeType.
  /// @throws DomainError if validation fails.
  void AddNodeType(std::string name, std::string color, Shape shape, std::string frame_color);
  /// Delegate over InsertRelationType.
  /// @throws DomainError if validation fails.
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
  /// Validates without mutating state; on success inserts the type.
  /// @return Void on success, or collected OntologyErrors.
  std::expected<void, OntologyErrors> InsertNodeType(std::string name, std::string color,
                                                     Shape shape, std::string frame_color);
  /// Validates without mutating state; on success inserts the type.
  /// @return Void on success, or collected OntologyErrors.
  std::expected<void, OntologyErrors> InsertRelationType(std::string name, std::string color,
                                                         Arrow arrow, bool symmetric,
                                                         bool transitive);
  static std::string FormatOntologyErrors(const OntologyErrors& errors);

  NodeTypes ontology_node_;
  RelationTypes ontology_relation_;
};

/// Error of Ontology::FromSnapshot: partial ontology (valid types only) + collected errors.
struct OntologyFromSnapshotError {
  Ontology partial;
  OntologyErrors errors;
};

}  // namespace ravel

#endif  // RAVEL_CORE_INCLUDE_ONTOLOGY_HPP_
