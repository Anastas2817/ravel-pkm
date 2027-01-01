#ifndef RAVEL_CORE_INCLUDE_ALLOWED_CYCLES_HPP_
#define RAVEL_CORE_INCLUDE_ALLOWED_CYCLES_HPP_

#include "graph.hpp"
#include "types.hpp"

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

namespace ravel {

/// Failure category reported while restoring AllowedCycles from a snapshot.
enum class AllowedCycleErrorCode : std::uint8_t { InvalidCycle, DuplicateCycle };

/// One invalid or duplicate cycle mark; context is diagnostic, cycle holds its relation ids.
struct AllowedCycleError {
  AllowedCycleErrorCode code;
  std::string context;
  std::vector<std::uint64_t> cycle;
};

using AllowedCycleErrors = std::vector<AllowedCycleError>;

/// User-marked cycle hints stored canonically: each cycle is rotated to start from
/// its largest (newest) relation id (traversal direction kept), outer list sorted
/// and free of duplicates. Owns the filtering policy; neither Graph nor storage depends on it.
class AllowedCycles {
 public:
  using Cycle = std::vector<RelationId>;
  using CycleList = std::vector<Cycle>;

  bool operator==(const AllowedCycles&) const noexcept = default;

  /// All marks are canonicalized and sorted; Controller::Open maps errors to
  /// mapped by Controller to InvalidData.
  /// @return Restored AllowedCycles on success, or AllowedCycleErrors for every cycle that is
  /// empty, references a dead relation id, is not a SIMPLE closed single-type path, or duplicates
  /// another cycle (also up to rotation). Invalid cycles are skipped; bad_alloc is not caught.
  [[nodiscard]] static std::expected<AllowedCycles, AllowedCycleErrors> FromCycles(
      const Graph& g, CycleList cycles);

  /// @throws DomainError if cycle is stale (IsStale) or not simple (IsSimple), or is already
  /// recorded (up to rotation). Appends in amortized O(1) when the new canonical cycle is
  /// greater than the last one (typical for a newly completed cycle with the newest relation
  /// id); keeps cycles_ sorted. Strong exception guarantee: on DomainError or std::bad_alloc
  /// cycles_ is unchanged.
  void Add(const Graph& g, const Cycle& cycle);

  /// Drops only stale marks (a dead edge, broken closure or mixed relation type) and
  /// returns unmarked hints. Absence of a cycle from FindCycleHints does not drop its mark.
  /// Strong exception guarantee via commit-at-end swap: on std::bad_alloc cycles_ is unchanged.
  [[nodiscard]] CycleList FilterHints(const Graph& g);

  /// @return Stored marks without stale ones (unique simple closed single-type cycles on
  /// alive edges, each starting with its max relation id, sorted ascending). Pure read:
  /// internal cycles_ may still lazily hold stale marks until FilterHints, never this output.
  /// @throws std::bad_alloc; on failure the object is unchanged (strong guarantee).
  [[nodiscard]] CycleList Cycles(const Graph& g) const;

 private:
  static bool IsStale(const Graph& g, const Cycle& cycle);
  static bool IsSimple(const Graph& g, const Cycle& cycle);
  static CycleList WithoutStale(const Graph& g, const CycleList& source);
  static void CanonicalizeInPlace(Cycle& cycle);
  CycleList cycles_;
};

}  // namespace ravel

#endif  // RAVEL_CORE_INCLUDE_ALLOWED_CYCLES_HPP_
