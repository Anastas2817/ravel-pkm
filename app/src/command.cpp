#include "command.hpp"

#include <cassert>
#include <utility>

namespace ravel::app {

CommandResult AddNodeCmd::Do(ravel::Graph& g) {
  if (!obtained_id.has_value()) {
    obtained_id = g.AddNode(title, type, description, size, initial_position);
  } else {
    g.RestoreNodes({*obtained_id});
  }
  return {};
}

CommandResult AddNodeCmd::Undo(ravel::Graph& g) {
  assert(obtained_id.has_value());
  g.DeleteNodes({*obtained_id});
  return {};
}

CommandResult AddRelationCmd::Do(ravel::Graph& g) {
  if (!obtained_id.has_value()) {
    obtained_id = g.AddRelation(from, to, type, description);
  } else {
    g.RestoreRelations({*obtained_id});
  }
  return {};
}

CommandResult AddRelationCmd::Undo(ravel::Graph& g) {
  assert(obtained_id.has_value());
  g.DeleteRelations({*obtained_id});
  return {};
}

CommandResult DeleteCmd::Do(ravel::Graph& g) {
  deleted_relations = g.Delete(node_ids, rel_ids);
  return {};
}

CommandResult DeleteCmd::Undo(ravel::Graph& g) const {
  g.Restore(node_ids, deleted_relations);
  return {};
}

CommandResult MoveNodeCmd::Do(ravel::Graph& g) {
  from = g.MoveNode(id, to);
  return {};
}

CommandResult MoveNodeCmd::Undo(ravel::Graph& g) const {
  g.MoveNode(id, from);
  return {};
}

CommandResult ChangeNodeCmd::Do(ravel::Graph& g) {
  prev = g.ChangeNode(id, title, type, description, size);
  return {};
}

CommandResult ChangeNodeCmd::Undo(ravel::Graph& g) const {
  g.ChangeNode(id, prev.title, prev.type, prev.description, prev.size);
  return {};
}

CommandResult ChangeRelationCmd::Do(ravel::Graph& g) {
  prev = g.ChangeRelation(id, type, description);
  return {};
}

CommandResult ChangeRelationCmd::Undo(ravel::Graph& g) const {
  g.ChangeRelation(id, prev.type, prev.description);
  return {};
}

CommandResult Do(AnyCommand& c, ravel::Graph& g) {
  return std::visit([&g](auto& x) { return x.Do(g); }, c);
}

CommandResult Undo(AnyCommand& c, ravel::Graph& g) {
  return std::visit([&g](auto& x) { return x.Undo(g); }, c);
}

CommandResult CommandChronicle::Undo(ravel::Graph& g) {
  if (bookmark_ == 0) {
    return std::unexpected(CommandError::NothingToUndo);
  }
  CommandResult res = ravel::app::Undo(chronicle_[bookmark_ - 1], g);
  if (res) {
    --bookmark_;
  }
  return res;
}

CommandResult CommandChronicle::Redo(ravel::Graph& g) {
  if (bookmark_ >= chronicle_.size()) {
    return std::unexpected(CommandError::NothingToRedo);
  }
  CommandResult res = ravel::app::Do(chronicle_[bookmark_], g);
  if (res) {
    ++bookmark_;
  }
  return res;
}

}  // namespace ravel::app
