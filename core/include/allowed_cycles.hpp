#ifndef RAVEL_CORE_INCLUDE_ALLOWED_CYCLES_HPP_
#define RAVEL_CORE_INCLUDE_ALLOWED_CYCLES_HPP_

#include "graph.hpp"
#include "types.hpp"

#include <vector>

namespace ravel {

/// User-marked cycle hints (relation id lists in traversal order).
/// Owns the filtering policy; neither Graph nor storage depends on it.
class AllowedCycles {
 public:
  using Cycle = std::vector<RelationId>;
  using CycleList = std::vector<Cycle>;

  bool operator==(const AllowedCycles&) const noexcept = default;

  /// @return Marks whose relation ids are all alive in g; outer list sorted, inner order kept.
  [[nodiscard]] static AllowedCycles FromCycles(const Graph& g, CycleList cycles);

  /// Adds a mark unless the exact traversal sequence is already recorded.
  void Add(const Cycle& cycle);

  /// Keeps only marks matching current FindCycleHints(g) and returns the unmarked hints.
  [[nodiscard]] CycleList FilterHints(const Graph& g);

  /// @return Stored marks (inner order is traversal order, matched by FilterHints).
  [[nodiscard]] const CycleList& Cycles() const noexcept {
    return cycles_;
  }

 private:
  CycleList cycles_;
};

}  // namespace ravel

#endif  // RAVEL_CORE_INCLUDE_ALLOWED_CYCLES_HPP_
