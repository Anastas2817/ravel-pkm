#ifdef _MSC_VER
#pragma warning(disable : 26495 26819)
#endif

#include "storage.hpp"

#include <algorithm>
#include <format>
#include <initializer_list>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

using nlohmann::json;

namespace ravel::storage {
namespace {

void CheckKnownKeys(const json& obj, std::initializer_list<std::string_view> allowed,
                    std::string_view context) {
  if (!obj.is_object()) {
    throw std::runtime_error(
        std::format("JsonStorage::Load: {} must be object, got {}", context, obj.type_name()));
  }
  for (const auto& item : obj.items()) {
    const std::string& key = item.key();
    const bool known = std::ranges::any_of(allowed, [&](std::string_view k) { return k == key; });
    if (!known) {
      throw std::runtime_error(
          std::format("JsonStorage::Load: unknown key '{}' in {}", key, context));
    }
  }
}

std::uint64_t ReadUnsignedField(const json& obj, const char* key, std::string_view context) {
  const json& value = obj.at(key);
  if (!value.is_number_unsigned()) {
    throw std::runtime_error(
        std::format("JsonStorage::Load: {}.{} must be non-negative integer, got {}", context, key,
                    value.type_name()));
  }
  return value.get<std::uint64_t>();
}

NodeTypeSnapshots ParseNodeTypes(const json& arr) {
  if (!arr.is_array()) {
    throw std::runtime_error(
        std::format("JsonStorage::Load: node_types must be array, got {}", arr.type_name()));
  }
  NodeTypeSnapshots result;
  for (std::size_t i = 0; i < arr.size(); ++i) {
    const json& el = arr[i];
    CheckKnownKeys(el, {"name", "color", "shape", "frame_color"}, std::format("node_types[{}]", i));
    const std::string name = el.at("name").get<std::string>();
    if (result.contains(name)) {
      throw std::runtime_error(std::format("JsonStorage::Load: repeated NodeType name '{}'", name));
    }
    result.emplace(
        name, NodeTypeSnapshot{el.at("color").get<std::string>(), el.at("shape").get<std::string>(),
                               el.at("frame_color").get<std::string>()});
  }
  return result;
}

RelationTypeSnapshots ParseRelationTypes(const json& arr) {
  if (!arr.is_array()) {
    throw std::runtime_error(
        std::format("JsonStorage::Load: relation_types must be array, got {}", arr.type_name()));
  }
  RelationTypeSnapshots result;
  for (std::size_t i = 0; i < arr.size(); ++i) {
    const json& el = arr[i];
    CheckKnownKeys(el, {"name", "color", "arrow", "symmetric", "transitive"},
                   std::format("relation_types[{}]", i));
    const std::string name = el.at("name").get<std::string>();
    if (result.contains(name)) {
      throw std::runtime_error(
          std::format("JsonStorage::Load: repeated RelationType name '{}'", name));
    }
    result.emplace(name, RelationTypeSnapshot{
                             el.at("color").get<std::string>(), el.at("arrow").get<std::string>(),
                             el.at("symmetric").get<bool>(), el.at("transitive").get<bool>()});
  }
  return result;
}

Position ParsePosition(const json& obj, std::string_view context) {
  CheckKnownKeys(obj, {"x", "y"}, context);
  return Position(obj.at("x").get<double>(), obj.at("y").get<double>());
}

std::vector<NodeSnapshot> ParseNodes(const json& arr) {
  if (!arr.is_array()) {
    throw std::runtime_error(
        std::format("JsonStorage::Load: nodes must be array, got {}", arr.type_name()));
  }
  std::vector<NodeSnapshot> result;
  result.reserve(arr.size());
  for (std::size_t i = 0; i < arr.size(); ++i) {
    const json& el = arr[i];
    const std::string context = std::format("nodes[{}]", i);
    CheckKnownKeys(el, {"id", "title", "type", "description", "size", "position"}, context);
    result.push_back(NodeSnapshot{static_cast<NodeId>(ReadUnsignedField(el, "id", context)),
                                  el.at("title").get<std::string>(),
                                  el.at("type").get<std::string>(),
                                  el.value("description", std::string{}), el.value("size", 1.0),
                                  ParsePosition(el.at("position"), context + ".position")});
  }
  return result;
}

std::vector<RelationSnapshot> ParseRelations(const json& arr) {
  if (!arr.is_array()) {
    throw std::runtime_error(
        std::format("JsonStorage::Load: relations must be array, got {}", arr.type_name()));
  }
  std::vector<RelationSnapshot> result;
  result.reserve(arr.size());
  for (std::size_t i = 0; i < arr.size(); ++i) {
    const json& el = arr[i];
    const std::string context = std::format("relations[{}]", i);
    CheckKnownKeys(el, {"id", "from", "to", "type", "description"}, context);
    result.push_back(RelationSnapshot{static_cast<RelationId>(ReadUnsignedField(el, "id", context)),
                                      static_cast<NodeId>(ReadUnsignedField(el, "from", context)),
                                      static_cast<NodeId>(ReadUnsignedField(el, "to", context)),
                                      el.at("type").get<std::string>(),
                                      el.value("description", std::string{})});
  }
  return result;
}

std::vector<std::vector<RelationId>> ParseAllowedCycles(const json& value) {
  if (!value.is_array()) {
    throw std::runtime_error(
        std::format("JsonStorage::Load: allowed_cycles must be array, got {}", value.type_name()));
  }
  std::vector<std::vector<RelationId>> allowed_cycles;
  allowed_cycles.reserve(value.size());
  for (std::size_t i = 0; i < value.size(); ++i) {
    const json& el = value[i];
    if (!el.is_array()) {
      throw std::runtime_error(std::format(
          "JsonStorage::Load: allowed_cycles[{}] must be array, got {}", i, el.type_name()));
    }
    std::vector<RelationId> cycle;
    cycle.reserve(el.size());
    for (std::size_t j = 0; j < el.size(); ++j) {
      const json& item = el[j];
      if (!item.is_number_unsigned()) {
        throw std::runtime_error(std::format(
            "JsonStorage::Load: allowed_cycles[{}][{}] must be non-negative integer, got {}", i, j,
            item.type_name()));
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

void JsonStorage::Save(const FileDoc& f, std::ostream& out) {
  if (!out) {
    throw std::runtime_error("JsonStorage::Save: output stream is in fail state");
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
    // E.g. type_error.316 on invalid UTF-8 in strings; bad_alloc stays uncaught.
    throw std::runtime_error(std::string("JsonStorage::Save: ") + e.what());
  }

  out << serialized;

  if (!out) {
    throw std::runtime_error("JsonStorage::Save: failed to write");
  }
}

FileDoc JsonStorage::Load(std::istream& in) {
  if (!in) {
    throw std::runtime_error("JsonStorage::Load: input stream is in fail state");
  }
  try {
    const json j = json::parse(in);
    CheckKnownKeys(
        j,
        {"format_version", "node_types", "relation_types", "nodes", "relations", "allowed_cycles"},
        "root");
    const auto& fv = j.at("format_version");
    if (!fv.is_number_unsigned() || fv != kFormatVersion) {
      const std::string actual = fv.is_number() ? fv.dump() : fv.type_name();
      throw std::runtime_error(std::format(
          "JsonStorage::Load: wrong format_version (expected {}, got {})", kFormatVersion, actual));
    }

    GraphSnapshot g;
    g.ontology_node = ParseNodeTypes(j.at("node_types"));
    g.ontology_relation = ParseRelationTypes(j.at("relation_types"));
    g.nodes = ParseNodes(j.at("nodes"));
    g.relations = ParseRelations(j.at("relations"));
    const std::vector<std::vector<RelationId>> allowed_cycles =
        ParseAllowedCycles(j.at("allowed_cycles"));

    if (!in) {
      throw std::runtime_error("JsonStorage::Load: stream error");
    }
    return FileDoc{.snapshot = std::move(g), .allowed_cycles = allowed_cycles};
  } catch (const json::exception& e) {
    throw std::runtime_error(std::string("JsonStorage::Load: ") + e.what());
  }
}

}  // namespace ravel::storage
