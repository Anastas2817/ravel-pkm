#ifdef _MSC_VER
#pragma warning(disable : 26495 26819)
#endif

#include "storage.hpp"

#include <algorithm>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

using nlohmann::json;

namespace ravel::storage {
namespace {

using Errors = std::vector<StorageError>;

bool CheckKnownKeys(const json& obj, std::initializer_list<std::string_view> allowed,
                    const std::string& context, Errors& errors) {
  if (!obj.is_object()) {
    errors.push_back({StorageErrorCode::NonObject,
                      std::format("{}: expected object, got {}", context, obj.type_name()),
                      std::vector<StorageErrorArg>{context, std::string(obj.type_name())}});
    return false;
  }
  for (const auto& item : obj.items()) {
    const std::string& key = item.key();
    const bool known = std::ranges::any_of(allowed, [&](std::string_view k) { return k == key; });
    if (!known) {
      errors.push_back({StorageErrorCode::UnknownKey, std::format("{}.{}", context, key),
                        std::vector<StorageErrorArg>{context, key}});
    }
  }
  return true;
}

const json* FindField(const json& obj, const char* key, const std::string& field_context,
                      Errors& errors) {
  try {
    return &obj.at(key);
  } catch (const json::out_of_range& e) {
    errors.push_back({StorageErrorCode::MissingKey, std::format("{}: {}", field_context, e.what()),
                      std::vector<StorageErrorArg>{field_context, std::string(key)}});
    return nullptr;
  }
}

template <typename T>
std::optional<T> ReadField(const json& obj, const char* key, const std::string& context,
                           Errors& errors) {
  const std::string field_context = std::format("{}.{}", context, key);
  const json* value = FindField(obj, key, field_context, errors);
  if (value == nullptr) {
    return std::nullopt;
  }
  bool type_ok = false;
  std::string_view expected;
  if constexpr (std::is_same_v<T, std::string>) {
    type_ok = value->is_string();
    expected = "string";
  } else if constexpr (std::is_same_v<T, bool>) {
    type_ok = value->is_boolean();
    expected = "boolean";
  } else if constexpr (std::is_same_v<T, double>) {
    type_ok = value->is_number();
    expected = "number";
  } else {
    static_assert(std::is_same_v<T, std::uint64_t>, "unsupported ReadField type");
    type_ok = value->is_number_unsigned();
    expected = "non-negative integer";
  }
  if (!type_ok) {
    errors.push_back(
        {StorageErrorCode::WrongFieldType,
         std::format("{}: expected {}, got {}", field_context, expected, value->type_name()),
         std::vector<StorageErrorArg>{field_context, std::string(expected),
                                      std::string(value->type_name())}});
    return std::nullopt;
  }
  return value->get<T>();
}

std::string ReadOptionalStringField(const json& obj, const char* key, const std::string& context,
                                    Errors& errors) {
  if (!obj.contains(key)) {
    return {};
  }
  return ReadField<std::string>(obj, key, context, errors).value_or("");
}

double ReadOptionalDoubleField(const json& obj, const char* key, const std::string& context,
                               double fallback, Errors& errors) {
  if (!obj.contains(key)) {
    return fallback;
  }
  return ReadField<double>(obj, key, context, errors).value_or(fallback);
}

NodeTypeSnapshots ParseNodeTypes(const json& arr, Errors& errors) {
  if (!arr.is_array()) {
    errors.push_back({StorageErrorCode::NonArray,
                      std::format("node_types: expected array, got {}", arr.type_name()),
                      std::vector<StorageErrorArg>{"node_types", std::string(arr.type_name())}});
    return {};
  }
  NodeTypeSnapshots result;
  for (std::size_t i = 0; i < arr.size(); ++i) {
    const json& el = arr[i];
    const std::string context = std::format("node_types[{}]", i);
    if (!CheckKnownKeys(el, {"name", "color", "shape", "frame_color"}, context, errors)) {
      continue;
    }
    const auto name = ReadField<std::string>(el, "name", context, errors);
    const auto color = ReadField<std::string>(el, "color", context, errors);
    const auto shape = ReadField<std::string>(el, "shape", context, errors);
    const auto frame_color = ReadField<std::string>(el, "frame_color", context, errors);
    if (!name || !color || !shape || !frame_color) {
      continue;
    }
    if (!result.emplace(*name, NodeTypeSnapshot{*color, *shape, *frame_color}).second) {
      errors.push_back({StorageErrorCode::RepeatedTypeName,
                        std::format("{}.name: repeated NodeType name '{}'", context, *name),
                        std::vector<StorageErrorArg>{context, *name}});
    }
  }
  return result;
}

RelationTypeSnapshots ParseRelationTypes(const json& arr, Errors& errors) {
  if (!arr.is_array()) {
    errors.push_back(
        {StorageErrorCode::NonArray,
         std::format("relation_types: expected array, got {}", arr.type_name()),
         std::vector<StorageErrorArg>{"relation_types", std::string(arr.type_name())}});
    return {};
  }
  RelationTypeSnapshots result;
  for (std::size_t i = 0; i < arr.size(); ++i) {
    const json& el = arr[i];
    const std::string context = std::format("relation_types[{}]", i);
    if (!CheckKnownKeys(el, {"name", "color", "arrow", "symmetric", "transitive"}, context,
                        errors)) {
      continue;
    }
    const auto name = ReadField<std::string>(el, "name", context, errors);
    const auto color = ReadField<std::string>(el, "color", context, errors);
    const auto arrow = ReadField<std::string>(el, "arrow", context, errors);
    const auto symmetric = ReadField<bool>(el, "symmetric", context, errors);
    const auto transitive = ReadField<bool>(el, "transitive", context, errors);
    if (!name || !color || !arrow || !symmetric || !transitive) {
      continue;
    }
    if (!result.emplace(*name, RelationTypeSnapshot{*color, *arrow, *symmetric, *transitive})
             .second) {
      errors.push_back({StorageErrorCode::RepeatedTypeName,
                        std::format("{}.name: repeated RelationType name '{}'", context, *name),
                        std::vector<StorageErrorArg>{context, *name}});
    }
  }
  return result;
}

std::optional<Position> ParsePosition(const json& obj, const std::string& context, Errors& errors) {
  if (!CheckKnownKeys(obj, {"x", "y"}, context, errors)) {
    return std::nullopt;
  }
  const auto x = ReadField<double>(obj, "x", context, errors);
  const auto y = ReadField<double>(obj, "y", context, errors);
  if (!x || !y) {
    return std::nullopt;
  }
  return Position(*x, *y);
}

std::vector<NodeSnapshot> ParseNodes(const json& arr, Errors& errors) {
  if (!arr.is_array()) {
    errors.push_back({StorageErrorCode::NonArray,
                      std::format("nodes: expected array, got {}", arr.type_name()),
                      std::vector<StorageErrorArg>{"nodes", std::string(arr.type_name())}});
    return {};
  }
  std::vector<NodeSnapshot> result;
  result.reserve(arr.size());
  for (std::size_t i = 0; i < arr.size(); ++i) {
    const json& el = arr[i];
    const std::string context = std::format("nodes[{}]", i);
    if (!CheckKnownKeys(el, {"id", "title", "type", "description", "size", "position"}, context,
                        errors)) {
      continue;
    }
    const auto id = ReadField<std::uint64_t>(el, "id", context, errors);
    const auto title = ReadField<std::string>(el, "title", context, errors);
    const auto type = ReadField<std::string>(el, "type", context, errors);
    const std::string description = ReadOptionalStringField(el, "description", context, errors);
    const double size = ReadOptionalDoubleField(el, "size", context, 1.0, errors);

    std::optional<Position> position;
    const std::string pos_context = context + ".position";
    if (const json* pos_json = FindField(el, "position", pos_context, errors)) {
      position = ParsePosition(*pos_json, pos_context, errors);
    }
    if (!id || !title || !type || !position) {
      continue;
    }
    result.push_back(
        NodeSnapshot{static_cast<NodeId>(*id), *title, *type, description, size, *position});
  }
  return result;
}

std::vector<RelationSnapshot> ParseRelations(const json& arr, Errors& errors) {
  if (!arr.is_array()) {
    errors.push_back({StorageErrorCode::NonArray,
                      std::format("relations: expected array, got {}", arr.type_name()),
                      std::vector<StorageErrorArg>{"relations", std::string(arr.type_name())}});
    return {};
  }
  std::vector<RelationSnapshot> result;
  result.reserve(arr.size());
  for (std::size_t i = 0; i < arr.size(); ++i) {
    const json& el = arr[i];
    const std::string context = std::format("relations[{}]", i);
    if (!CheckKnownKeys(el, {"id", "from", "to", "type", "description"}, context, errors)) {
      continue;
    }
    const auto id = ReadField<std::uint64_t>(el, "id", context, errors);
    const auto from = ReadField<std::uint64_t>(el, "from", context, errors);
    const auto to = ReadField<std::uint64_t>(el, "to", context, errors);
    const auto type = ReadField<std::string>(el, "type", context, errors);
    const std::string description = ReadOptionalStringField(el, "description", context, errors);
    if (!id || !from || !to || !type) {
      continue;
    }
    result.push_back(RelationSnapshot{static_cast<RelationId>(*id), static_cast<NodeId>(*from),
                                      static_cast<NodeId>(*to), *type, description});
  }
  return result;
}

std::vector<std::vector<RelationId>> ParseAllowedCycles(const json& value, Errors& errors) {
  if (!value.is_array()) {
    errors.push_back(
        {StorageErrorCode::NonArray,
         std::format("allowed_cycles: expected array, got {}", value.type_name()),
         std::vector<StorageErrorArg>{"allowed_cycles", std::string(value.type_name())}});
    return {};
  }
  std::vector<std::vector<RelationId>> allowed_cycles;
  allowed_cycles.reserve(value.size());
  for (std::size_t i = 0; i < value.size(); ++i) {
    const json& el = value[i];
    if (!el.is_array()) {
      errors.push_back(
          {StorageErrorCode::NonArray,
           std::format("allowed_cycles[{}]: expected array, got {}", i, el.type_name()),
           std::vector<StorageErrorArg>{std::format("allowed_cycles[{}]", i),
                                        std::string(el.type_name())}});
      continue;
    }
    std::vector<RelationId> cycle;
    cycle.reserve(el.size());
    for (std::size_t j = 0; j < el.size(); ++j) {
      const json& item = el[j];
      if (!item.is_number_unsigned()) {
        errors.push_back({StorageErrorCode::WrongFieldType,
                          std::format("allowed_cycles[{}][{}]: expected non-negative integer, "
                                      "got {}",
                                      i, j, item.type_name()),
                          std::vector<StorageErrorArg>{std::format("allowed_cycles[{}][{}]", i, j),
                                                       std::string("non-negative integer"),
                                                       std::string(item.type_name())}});
        continue;
      }
      cycle.push_back(item.get<RelationId>());
    }
    allowed_cycles.push_back(std::move(cycle));
  }
  return allowed_cycles;
}

void WriteNodeTypes(const NodeTypeSnapshots& types, json& out) {
  out["node_types"] = json::array();
  for (const auto& [name, type] : types) {
    json obj;
    obj["name"] = name;
    obj["color"] = type.color;
    obj["shape"] = type.shape;
    obj["frame_color"] = type.frame_color;
    out["node_types"].push_back(std::move(obj));
  }
}

void WriteRelationTypes(const RelationTypeSnapshots& types, json& out) {
  out["relation_types"] = json::array();
  for (const auto& [name, type] : types) {
    json obj;
    obj["name"] = name;
    obj["color"] = type.color;
    obj["arrow"] = type.arrow;
    obj["symmetric"] = type.symmetric;
    obj["transitive"] = type.transitive;
    out["relation_types"].push_back(std::move(obj));
  }
}

void WriteNodes(const std::vector<NodeSnapshot>& nodes, json& out) {
  out["nodes"] = json::array();
  for (const auto& node : nodes) {
    json obj;
    obj["id"] = node.id;
    obj["title"] = node.title;
    obj["type"] = node.type;
    if (!node.description.empty()) {
      obj["description"] = node.description;
    }
    if (node.size != 1) {
      obj["size"] = node.size;
    }
    obj["position"] = json{{"x", node.position.x}, {"y", node.position.y}};
    out["nodes"].push_back(std::move(obj));
  }
}

void WriteRelations(const std::vector<RelationSnapshot>& relations, json& out) {
  out["relations"] = json::array();
  for (const auto& relation : relations) {
    json obj;
    obj["id"] = relation.id;
    obj["from"] = relation.from;
    obj["to"] = relation.to;
    obj["type"] = relation.type;
    if (!relation.description.empty()) {
      obj["description"] = relation.description;
    }
    out["relations"].push_back(std::move(obj));
  }
}

}  // namespace

SaveResult JsonStorage::Save(const FileDoc& f, std::ostream& out) {
  if (!out) {
    return std::unexpected(StorageError{StorageErrorCode::OutputFailed,
                                        "output stream is in fail state",
                                        std::vector<StorageErrorArg>{}});
  }
  std::string serialized;
  try {
    json j;
    j["format_version"] = kFormatVersion;
    WriteNodeTypes(f.snapshot.ontology_node, j);
    WriteRelationTypes(f.snapshot.ontology_relation, j);
    WriteNodes(f.snapshot.nodes, j);
    WriteRelations(f.snapshot.relations, j);

    j["allowed_cycles"] = json::array();
    for (const auto& cycle : f.allowed_cycles) {
      j["allowed_cycles"].push_back(cycle);
    }
    serialized = j.dump(2);
  } catch (const json::exception& e) {
    // type_error.316 is raised on invalid UTF-8 in strings; bad_alloc stays uncaught.
    const StorageErrorCode code =
        e.id == 316 ? StorageErrorCode::InvalidUTF8 : StorageErrorCode::OutputFailed;
    return std::unexpected(StorageError{code, e.what(), std::vector<StorageErrorArg>{}});
  }

  out << serialized;
  if (!out) {
    return std::unexpected(StorageError{StorageErrorCode::OutputFailed, "failed to write",
                                        std::vector<StorageErrorArg>{}});
  }
  return {};
}

LoadResult JsonStorage::Load(std::istream& in) {
  if (!in) {
    return std::unexpected(Errors{{StorageErrorCode::InputFailed, "input stream is in fail state",
                                   std::vector<StorageErrorArg>{}}});
  }
  try {
    const json j = json::parse(in);
    Errors errors;
    if (!CheckKnownKeys(j,
                        {"format_version", "node_types", "relation_types", "nodes", "relations",
                         "allowed_cycles"},
                        "root", errors)) {
      return std::unexpected(std::move(errors));
    }

    if (const json* fv = FindField(j, "format_version", "root.format_version", errors)) {
      if (!fv->is_number_unsigned() || *fv != kFormatVersion) {
        const std::string actual = fv->is_number() ? fv->dump() : fv->type_name();
        errors.push_back(
            {StorageErrorCode::InvalidFormatVersion,
             std::format("root.format_version: expected {}, got {}", kFormatVersion, actual),
             std::vector<StorageErrorArg>{kFormatVersion, actual}});
      }
    }

    FileDoc doc;
    if (const json* v = FindField(j, "node_types", "root.node_types", errors)) {
      doc.snapshot.ontology_node = ParseNodeTypes(*v, errors);
    }
    if (const json* v = FindField(j, "relation_types", "root.relation_types", errors)) {
      doc.snapshot.ontology_relation = ParseRelationTypes(*v, errors);
    }
    if (const json* v = FindField(j, "nodes", "root.nodes", errors)) {
      doc.snapshot.nodes = ParseNodes(*v, errors);
    }
    if (const json* v = FindField(j, "relations", "root.relations", errors)) {
      doc.snapshot.relations = ParseRelations(*v, errors);
    }
    if (const json* v = FindField(j, "allowed_cycles", "root.allowed_cycles", errors)) {
      doc.allowed_cycles = ParseAllowedCycles(*v, errors);
    }

    if (!in) {
      errors.push_back(
          {StorageErrorCode::InputFailed, "input stream error", std::vector<StorageErrorArg>{}});
    }
    if (!errors.empty()) {
      return std::unexpected(std::move(errors));
    }
    return doc;
  } catch (const json::parse_error& e) {
    return std::unexpected(Errors{{StorageErrorCode::ParseError, e.what(),
                                   std::vector<StorageErrorArg>{std::string(e.what())}}});
  } catch (const json::exception& e) {
    // Safety net: field types and keys are pre-checked above, so only JSON-internal
    // errors (e.g. type_error.316 on invalid UTF-8 while parsing) can reach here.
    const StorageErrorCode code =
        e.id == 316 ? StorageErrorCode::InvalidUTF8 : StorageErrorCode::ParseError;
    return std::unexpected(Errors{{code, e.what(),
                                   code == StorageErrorCode::InvalidUTF8
                                       ? std::vector<StorageErrorArg>{}
                                       : std::vector<StorageErrorArg>{std::string(e.what())}}});
  }
}

}  // namespace ravel::storage
