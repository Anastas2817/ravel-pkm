#include "allowed_cycles.hpp"

#include "algorithms.hpp"

#include <algorithm>
#include <utility>

namespace ravel {

AllowedCycles AllowedCycles::FromCycles(const Graph& g, CycleList cycles) {
  AllowedCycles result;
  result.cycles_.reserve(cycles.size());
  for (auto& cycle : cycles) {
    const bool alive_only =
        std::ranges::all_of(cycle, [&](RelationId id) { return g.HasRelation(id); });
    if (alive_only) {
      result.cycles_.push_back(std::move(cycle));
    }
  }
  std::ranges::sort(result.cycles_);
  return result;
}

void AllowedCycles::Add(const Cycle& cycle) {
  if (std::ranges::find(cycles_, cycle) == cycles_.end()) {
    cycles_.push_back(cycle);
  }
}

AllowedCycles::CycleList AllowedCycles::FilterHints(const Graph& g) {
  CycleList actual = FindCycleHints(g);
  CycleList retained;
  retained.reserve(actual.size());
  for (auto it = actual.begin(); it != actual.end();) {
    if (std::ranges::find(cycles_, *it) != cycles_.end()) {
      retained.push_back(*it);
      it = actual.erase(it);
    } else {
      ++it;
    }
  }
  cycles_ = std::move(retained);
  return actual;
}

}  // namespace ravel
