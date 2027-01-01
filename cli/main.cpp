#include "controller.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using ravel::app::CommandResult;
using ravel::app::Controller;
using ravel::app::ControllerResult;
using ravel::app::NodeView;

void Require(bool condition, const std::string& message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

void Check(const ControllerResult& result, const std::string& operation) {
  if (!result) {
    throw std::runtime_error(operation + " failed with controller error " +
                             std::to_string(static_cast<int>(result.error().kind)));
  }
}

void Check(const CommandResult& result, const std::string& operation) {
  if (!result) {
    throw std::runtime_error(operation + " failed with command error " +
                             std::to_string(static_cast<int>(result.error())));
  }
}

void RequireSameEntities(const Controller& expected, const Controller& actual) {
  Require(expected.Nodes().size() == actual.Nodes().size(), "round-trip changed node count");
  for (const NodeView& node : expected.Nodes()) {
    const std::optional<NodeView> copy = actual.FindNode(node.id);
    Require(copy.has_value() && copy->title == node.title &&
                copy->description == node.description && copy->type == node.type &&
                copy->size == node.size && copy->position.x == node.position.x &&
                copy->position.y == node.position.y,
            "round-trip changed node " + std::to_string(node.id));
  }
  Require(expected.Relations().size() == actual.Relations().size(),
          "round-trip changed relation count");
  for (const ravel::app::RelationView& rel : expected.Relations()) {
    const auto copy = actual.FindRelation(rel.id);
    Require(copy.has_value() && copy->from == rel.from && copy->to == rel.to &&
                copy->type == rel.type && copy->description == rel.description &&
                copy->symmetric == rel.symmetric,
            "round-trip changed relation " + std::to_string(rel.id));
  }
}

std::vector<std::vector<ravel::RelationId>> Sorted(
    std::vector<std::vector<ravel::RelationId>> cycles) {
  std::ranges::sort(cycles);
  return cycles;
}

class TempFile {
 public:
  TempFile() {
    const auto stamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    std::random_device random;
    for (int attempt = 0; attempt < 100; ++attempt) {
      const auto nonce = (static_cast<std::uint64_t>(random()) << 32U) ^ random() ^ stamp ^ attempt;
      path_ = std::filesystem::temp_directory_path() /
              ("ravel-demo-" + std::to_string(nonce) + ".ravel.json");
      if (!std::filesystem::exists(path_)) {
        return;
      }
    }
    throw std::runtime_error("cannot allocate a temporary output path");
  }

  TempFile(const TempFile&) = delete;
  TempFile& operator=(const TempFile&) = delete;
  TempFile(TempFile&&) = delete;
  TempFile& operator=(TempFile&&) = delete;

  ~TempFile() {
    std::error_code error;
    std::filesystem::remove(path_, error);
    std::filesystem::remove(path_.string() + ".tmp", error);
  }

  const std::filesystem::path& path() const {
    return path_;
  }

 private:
  std::filesystem::path path_;
};

NodeView FindNode(const Controller& controller, ravel::NodeId id) {
  const std::optional<NodeView> node = controller.FindNode(id);
  Require(node.has_value(), "expected node " + std::to_string(id) + " to exist");
  return *node;
}

void Run(const std::filesystem::path& input_path) {
  Controller controller;
  Check(controller.Open(input_path), "open");
  const auto original_hints = Sorted(controller.CycleHints());

  const std::size_t original_nodes = controller.Nodes().size();
  const std::size_t original_relations = controller.Relations().size();
  std::cout << "[OK] open: " << original_nodes << " nodes, " << original_relations
            << " relations\n";

  const std::vector<std::string> types = controller.NodeTypeNames();
  Require(!types.empty(), "snapshot has no node types for the command demo");

  Check(controller.AddNode("ravel-demo scratch", types.front(), "temporary", 1.0, {10, 20}),
        "add node");
  const ravel::NodeId id = controller.Nodes().back().id;
  Check(controller.Undo(), "undo add node");
  Require(!controller.FindNode(id).has_value(), "undo add node left the node alive");
  Check(controller.Redo(), "redo add node");
  const NodeView added = FindNode(controller, id);
  std::cout << "[OK] add node + undo/redo: id=" << id << '\n';

  const ravel::Position moved{added.position.x + 40.0, added.position.y + 30.0};
  Check(controller.MoveNode(id, moved), "move node");
  Require(FindNode(controller, id).position.x == moved.x &&
              FindNode(controller, id).position.y == moved.y,
          "move node did not update the position");
  Check(controller.Undo(), "undo move node");
  Require(FindNode(controller, id).position.x == added.position.x &&
              FindNode(controller, id).position.y == added.position.y,
          "undo move node did not restore the position");
  Check(controller.Redo(), "redo move node");
  Require(FindNode(controller, id).position.x == moved.x &&
              FindNode(controller, id).position.y == moved.y,
          "redo move node did not restore the new position");
  std::cout << "[OK] move node + undo/redo\n";

  Check(controller.ChangeNode(id, "ravel-demo changed", added.type, "changed temporarily", 1.5),
        "change node");
  Require(FindNode(controller, id).title == "ravel-demo changed", "change node did not apply");
  Check(controller.Undo(), "undo change node");
  Require(FindNode(controller, id).title == added.title &&
              FindNode(controller, id).description == added.description &&
              FindNode(controller, id).size == added.size,
          "undo change node did not restore the fields");
  Check(controller.Redo(), "redo change node");
  Require(FindNode(controller, id).title == "ravel-demo changed" &&
              FindNode(controller, id).description == "changed temporarily" &&
              FindNode(controller, id).size == 1.5,
          "redo change node did not restore the new fields");
  std::cout << "[OK] change node + undo/redo\n";

  Check(controller.Delete({id}, {}), "delete node");
  Require(!controller.FindNode(id).has_value(), "delete node left the node alive");
  Check(controller.Undo(), "undo delete node");
  Require(controller.FindNode(id).has_value(), "undo delete node did not restore the node");
  Check(controller.Redo(), "redo delete node");
  Require(!controller.FindNode(id).has_value(), "redo delete node did not remove the node");
  std::cout << "[OK] delete node + undo/redo\n";

  const TempFile output;
  Check(controller.SaveAs(output.path()), "save round-trip");

  Controller reopened;
  Check(reopened.Open(output.path()), "reopen round-trip");
  RequireSameEntities(controller, reopened);
  Require(Sorted(reopened.CycleHints()) == original_hints, "round-trip changed allowed cycles");
  std::cout << "[OK] JSON round-trip: " << original_nodes << " nodes, " << original_relations
            << " relations\n";
  std::cout << "VERIFY PASSED: " << input_path.string() << '\n';
}

void PrintUsage(const char* executable) {
  std::cout
      << "Usage: " << executable << " <snapshot.ravel.json>\n"
      << "Opens a snapshot, exercises commands with undo/redo, and verifies JSON round-trip.\n";
}

}  // namespace

int main(int argc, char* argv[]) {
  const std::span args(argv, static_cast<std::size_t>(argc));
  if (args.size() == 2 && (std::string(args[1]) == "--help" || std::string(args[1]) == "-h")) {
    PrintUsage(args[0]);
    return 0;
  }
  if (args.size() != 2) {
    PrintUsage(args[0]);
    return 2;
  }

  try {
    Run(args[1]);
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "VERIFY FAILED: " << error.what() << '\n';
    return 1;
  }
}
