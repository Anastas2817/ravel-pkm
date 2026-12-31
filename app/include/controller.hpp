#ifndef RAVEL_APP_INCLUDE_CONTROLLER_HPP_
#define RAVEL_APP_INCLUDE_CONTROLLER_HPP_

#include "allowed_cycles.hpp"
#include "command.hpp"
#include "types.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace ravel::app {

enum class ControllerError : std::uint8_t {
  NoPath,
  IoError,
  NothingToUndo,
  NothingToRedo,
  DomainError
};
using ControllerResult = std::expected<void, ControllerError>;

struct NodeView {  // DTO
  ravel::NodeId id;
  std::string title;
  std::string description;
  double size = 0;
  ravel::Position position{0.0, 0.0};

  std::string type;
  std::string color;
  Shape shape;
  std::string frame_color;
};

struct NodeTypeView {  // DTO
  std::string name;
  std::string color;
  Shape shape;
  std::string frame_color;
};

struct RelationView {
  ravel::RelationId id;
  ravel::NodeId from;
  ravel::NodeId to;
  std::string description;

  std::string type;
  std::string color;
  Arrow arrow;
  bool symmetric;
};

class IDocumentStore;

class Controller {
 public:
  Controller();
  explicit Controller(std::unique_ptr<IDocumentStore> store);
  Controller(const Controller&) = delete;
  Controller& operator=(const Controller&) = delete;
  Controller(Controller&&) noexcept;
  Controller& operator=(Controller&&) noexcept;
  ~Controller();

  /// Builds a fresh session from @p p; replaces current state only on full success.
  ControllerResult Open(const std::filesystem::path& p);
  /// Saves to the session path via SaveAs; returns NoPath when no path is set.
  ControllerResult Save();
  /// Publishes via store_ and on success sets file_path and saved_bookmark.
  /// By value to avoid aliasing s_.file_path on assignment (Save() passes s_.file_path.value()).
  ControllerResult SaveAs(std::filesystem::path p);

  CommandResult AddNode(std::string title, std::string type, std::string description = "",
                        double size = 1, ravel::Position position = {0.0, 0.0});
  CommandResult AddRelation(ravel::NodeId from, ravel::NodeId to, std::string type,
                            std::string description = "");
  CommandResult Delete(std::set<ravel::NodeId> nodes, std::set<ravel::RelationId> rels);
  CommandResult Undo();
  CommandResult Redo();
  CommandResult MoveNode(ravel::NodeId id, ravel::Position to);
  CommandResult ChangeNode(ravel::NodeId id, std::string title, std::string type,
                           std::string description, double size);
  CommandResult ChangeRelation(ravel::RelationId id, std::string type, std::string description);

  std::vector<NodeView> Nodes() const;
  std::optional<NodeView> FindNode(ravel::NodeId id) const;
  std::vector<std::string> NodeTypeNames() const;

  std::vector<RelationView> Relations() const;
  std::optional<RelationView> FindRelation(ravel::RelationId id) const;
  std::vector<std::string> RelationTypeNames() const;

  std::vector<std::vector<RelationId>> CycleHints();
  void MarkCycleAllowed(const std::vector<RelationId>& hint);
  std::vector<std::uint8_t> HubHints() const;

  ControllerResult AddNodeType(std::string name, std::string color, Shape shape,
                               std::string frame_color);

 private:
  struct SessionState {
    ravel::Graph g;
    ravel::AllowedCycles allowed_cycles;
    ravel::app::CommandChronicle chronicle;
    std::optional<std::filesystem::path> file_path = std::nullopt;

    std::size_t saved_bookmark = 0;
  };
  SessionState s_;
  std::unique_ptr<IDocumentStore> store_;
};

}  // namespace ravel::app

#endif  // RAVEL_APP_INCLUDE_CONTROLLER_HPP_
