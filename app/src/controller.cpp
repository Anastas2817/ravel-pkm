#include "controller.hpp"

#include "algorithms.hpp"
#include "storage.hpp"

#include <algorithm>
#include <fstream>
#include <ranges>

namespace ravel::app {

ControllerResult Controller::Open(const std::filesystem::path& p) {
  std::ifstream file(p, std::ios::binary);
  if (!file) {
    return std::unexpected(ControllerError::NoPath);
  }

  SessionState next;

  auto loaded = ravel::storage::JsonStorage::Load(file);
  if (!loaded) {
    return std::unexpected(ControllerError::IoError);
  }

  try {
    ravel::storage::FileDoc cur = std::move(*loaded);
    auto graph = ravel::Graph::FromSnapshot(cur.snapshot);
    if (!graph) {
      return std::unexpected(ControllerError::DomainError);
    }
    next.g = std::move(*graph);
    auto cycles = ravel::AllowedCycles::FromCycles(next.g, std::move(cur.allowed_cycles));
    if (!cycles) {
      return std::unexpected(ControllerError::IoError);
    }
    next.allowed_cycles = std::move(*cycles);
    next.chronicle = ravel::app::CommandChronicle{};
    next.file_path = p;
    next.saved_bookmark_ = 0;
  } catch (const std::exception&) {
    return std::unexpected(ControllerError::IoError);
  }

  s_ = std::move(next);
  return {};
}

ControllerResult Controller::Save() {
  if (s_.file_path == std::nullopt) {
    return std::unexpected(ControllerError::NoPath);
  }

  return SaveAs(s_.file_path.value());
}

ControllerResult Controller::SaveAs(std::filesystem::path p) {
  std::filesystem::path temp = p;
  temp += ".tmp";

  std::ofstream file(temp, std::ios::binary);
  if (!file) {
    return std::unexpected(ControllerError::IoError);
  }

  try {
    const ravel::storage::FileDoc src{.snapshot = s_.g.ToSnapshot(),
                                      .allowed_cycles = s_.allowed_cycles.Cycles(s_.g)};
    if (!ravel::storage::JsonStorage::Save(src, file).has_value()) {
      throw std::runtime_error("save failed");
    }
    if (!file) {
      throw std::runtime_error("close failed");
    }
  } catch (const std::exception&) {
    file.close();
    std::error_code ec;
    std::filesystem::remove(temp, ec);
    return std::unexpected(ControllerError::IoError);
  }

  file.close();
  if (!file) {
    std::error_code ec;
    std::filesystem::remove(temp, ec);
    return std::unexpected(ControllerError::IoError);
  }
  std::error_code ec;
  std::filesystem::rename(temp, p, ec);
  if (ec) {
    std::filesystem::remove(temp, ec);
    return std::unexpected(ControllerError::IoError);
  }

  s_.file_path = std::move(p);
  s_.saved_bookmark_ = s_.chronicle.bookmark();
  return {};
}

CommandResult Controller::AddNode(std::string title, std::string type, std::string description,
                                  double size, ravel::Position position) {
  const ravel::app::AddNodeCmd cmd{.title = std::move(title),
                                   .type = std::move(type),
                                   .description = std::move(description),
                                   .size = size,
                                   .initial_position = position};
  return s_.chronicle.Execute(cmd, s_.g);
}

CommandResult Controller::AddRelation(ravel::NodeId from, ravel::NodeId to, std::string type,
                                      std::string description) {
  const ravel::app::AddRelationCmd cmd{
      .from = from, .to = to, .type = std::move(type), .description = std::move(description)};
  return s_.chronicle.Execute(cmd, s_.g);
}

CommandResult Controller::Delete(std::set<ravel::NodeId> nodes, std::set<ravel::RelationId> rels) {
  const ravel::app::DeleteCmd cmd{std::move(nodes), std::move(rels), {}};
  return s_.chronicle.Execute(cmd, s_.g);
}

CommandResult Controller::Undo() {
  return s_.chronicle.Undo(s_.g);
}

CommandResult Controller::Redo() {
  return s_.chronicle.Redo(s_.g);
}

CommandResult Controller::MoveNode(ravel::NodeId id, ravel::Position to) {
  const ravel::app::MoveNodeCmd cmd{.id = id, .to = to};
  return s_.chronicle.Execute(cmd, s_.g);
}

CommandResult Controller::ChangeNode(ravel::NodeId id, std::string title, std::string type,
                                     std::string description, double size) {
  // No-op guard applies only to LIVE nodes: a dead id must fall through to
  // the command and throw DomainError from core (see the
  // ChangeNodeUnknownIdThrowsThrough contract test).
  const std::optional<NodeView> node = FindNode(id);
  if (node.has_value() && node->title == title && node->type == type &&
      node->description == description && node->size == size) {
    return {};
  }
  const ravel::app::ChangeNodeCmd cmd{.id = id,
                                      .title = std::move(title),
                                      .type = std::move(type),
                                      .description = std::move(description),
                                      .size = size};
  return s_.chronicle.Execute(cmd, s_.g);
}

CommandResult Controller::ChangeRelation(ravel::RelationId id, std::string type,
                                         std::string description) {
  const std::optional<RelationView> rel = FindRelation(id);
  if (rel.has_value() && rel->type == type && rel->description == description) {
    return {};
  }
  const ravel::app::ChangeRelationCmd cmd{
      .id = id, .type = std::move(type), .description = std::move(description)};
  return s_.chronicle.Execute(cmd, s_.g);
}

std::vector<NodeView> Controller::Nodes() const {
  std::vector<NodeView> result;
  s_.g.ForEachLiveNode([this, &result](NodeId id, const Node& node) {
    const ravel::NodeType t = s_.g.ResolveNode(node.type);
    result.emplace_back(id, node.title, node.description, node.size, s_.g.GetPosition(id),
                        node.type, t.color, t.shape, t.frame_color);
    return true;
  });
  return result;
}

std::optional<NodeView> Controller::FindNode(ravel::NodeId id) const {
  for (const NodeView& node : this->Nodes()) {
    if (node.id == id) {
      return node;
    }
  }
  return std::nullopt;
}

std::vector<std::string> Controller::NodeTypeNames() const {
  std::vector<std::string> result;
  for (const std::string& key : s_.g.node_types() | std::views::keys) {
    result.emplace_back(key);
  }
  return result;
}

std::vector<RelationView> Controller::Relations() const {
  std::vector<RelationView> result;
  s_.g.ForEachLiveRelation([this, &result](RelationId id, const Relation& rel) {
    const ravel::RelationType t = s_.g.ResolveRelation(rel.type);
    result.emplace_back(id, rel.from, rel.to, rel.description, rel.type, t.color, t.arrow,
                        t.symmetric);
    return true;
  });
  return result;
}

std::optional<RelationView> Controller::FindRelation(ravel::RelationId id) const {
  for (const RelationView& rel : this->Relations()) {
    if (rel.id == id) {
      return rel;
    }
  }
  return std::nullopt;
}

std::vector<std::string> Controller::RelationTypeNames() const {
  std::vector<std::string> result;
  for (const std::string& key : s_.g.relation_types() | std::views::keys) {
    result.emplace_back(key);
  }
  return result;
}

std::vector<std::vector<RelationId>> Controller::CycleHints() {
  return s_.allowed_cycles.FilterHints(s_.g);
}

void Controller::MarkCycleAllowed(const std::vector<RelationId>& hint) {
  s_.allowed_cycles.Add(s_.g, hint);
}

std::vector<uint8_t> Controller::HubHints() const {
  return FindHubHints(s_.g);
}

ControllerResult Controller::AddNodeType(std::string name, std::string color, Shape shape,
                                         std::string frame_color) {
  s_.g.AddNodeType(std::move(name), std::move(color), shape, std::move(frame_color));
  return {};
}

}  // namespace ravel::app
