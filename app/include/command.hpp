#ifndef RAVEL_APP_INCLUDE_COMMAND_HPP_
#define RAVEL_APP_INCLUDE_COMMAND_HPP_

#include "graph.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace ravel::app {

enum class CommandError : std::uint8_t {
  UnknownType,
  EntityGone,
  QuotaExceeded,
  NothingToUndo,
  NothingToRedo
};

using CommandResult = std::expected<void, CommandError>;

// Redo path: an engaged obtained_id means this command has been executed and
// undone before; re-executing restores the exact same entity (soft-delete,
// ADR-002), it does NOT create a new one. Calling Do twice without an
// intervening Undo is a stack-contract violation, caught by the Restore*
// debug asserts. NodeId 0 is valid and therefore cannot serve as a sentinel.
struct AddNodeCmd {
  std::string title;
  std::string type;
  std::string description;
  double size = 1;
  Position initial_position{0.0, 0.0};  // helper without layout
  std::optional<ravel::NodeId> obtained_id = std::nullopt;
  CommandResult Do(ravel::Graph& g);
  CommandResult Undo(ravel::Graph& g);
};

// Same redo contract as AddNodeCmd: an engaged obtained_id => restore, not create.
struct AddRelationCmd {
  ravel::NodeId from = 0;
  ravel::NodeId to = 0;
  std::string type;
  std::string description;
  std::optional<ravel::RelationId> obtained_id = std::nullopt;
  CommandResult Do(ravel::Graph& g);
  CommandResult Undo(ravel::Graph& g);
};

struct DeleteCmd {
  std::set<ravel::NodeId> node_ids;
  std::set<ravel::RelationId> rel_ids;
  std::set<ravel::RelationId> deleted_relations;  // captured by Do()
  CommandResult Do(ravel::Graph& g);
  CommandResult Undo(ravel::Graph& g) const;
};

// Moves a node and captures its previous position for Undo.
struct MoveNodeCmd {
  ravel::NodeId id;
  ravel::Position from{};  // captured by Do()
  ravel::Position to;
  CommandResult Do(ravel::Graph& g);
  CommandResult Undo(ravel::Graph& g) const;
};

struct ChangeNodeCmd {
  ravel::NodeId id;
  std::string title;
  std::string type;
  std::string description;
  double size;
  ravel::Node prev{"", "", ""};  // captured by Do(); braces: parens would parse as a method
  CommandResult Do(ravel::Graph& g);
  CommandResult Undo(ravel::Graph& g) const;
};

struct ChangeRelationCmd {
  ravel::RelationId id;
  std::string type;
  std::string description;
  ravel::Relation prev{0, 0, "", ""};
  CommandResult Do(ravel::Graph& g);
  CommandResult Undo(ravel::Graph& g) const;
};

template <typename C>
concept Command = requires(C& c, ravel::Graph& g) {
  { c.Do(g) } -> std::same_as<CommandResult>;
  { c.Undo(g) } -> std::same_as<CommandResult>;
};
static_assert(Command<AddNodeCmd> && Command<AddRelationCmd> && Command<MoveNodeCmd> &&
              Command<ChangeNodeCmd> && Command<ChangeRelationCmd> && Command<DeleteCmd>);

using AnyCommand = std::variant<AddNodeCmd, AddRelationCmd, MoveNodeCmd, ChangeNodeCmd,
                                ChangeRelationCmd, DeleteCmd>;

CommandResult Do(AnyCommand& c, ravel::Graph& g);
CommandResult Undo(AnyCommand& c, ravel::Graph& g);

// The only point of state change in Graph.
class CommandChronicle {
 public:
  std::size_t bookmark() const noexcept {
    return bookmark_;
  }
  template <Command C>
  CommandResult Execute(C cmd, ravel::Graph& g) {
    CommandResult res = cmd.Do(g);
    if (res) {
      // NOLINTNEXTLINE(bugprone-narrowing-conversions): bookmark_ <=
      // chronicle_.size() (class invariant), so the size_t fits ptrdiff_t on
      // any platform where a vector of this size could exist.
      chronicle_.erase(chronicle_.begin() + static_cast<std::ptrdiff_t>(bookmark_),
                       chronicle_.end());
      chronicle_.emplace_back(std::move(cmd));
      ++bookmark_;
    }
    return res;
  }

  CommandResult Undo(ravel::Graph& g);

  CommandResult Redo(ravel::Graph& g);

 private:
  std::vector<AnyCommand> chronicle_;
  std::size_t bookmark_ = 0;  // invariant : 0 <= bookmark <= chronicle.size()
};

}  // namespace ravel::app

#endif  // RAVEL_APP_INCLUDE_COMMAND_HPP_
