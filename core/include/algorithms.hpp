#ifndef RAVEL_CORE_INCLUDE_ALGORITHMS_HPP_
#define RAVEL_CORE_INCLUDE_ALGORITHMS_HPP_

#include "graph.hpp"

#include <cstdint>
#include <vector>

namespace ravel {

/// @return Cycles (relation-id paths closing a DFS back edge) found only within each non-symmetric
/// relation type. Heuristic soft hints, not an acyclicity check: some cycles may not be reported.
std::vector<std::vector<RelationId>> FindCycleHints(const Graph& g);

/// @return Shadow levels indexed by node id (size = NodeSlotCount()):
/// 0 for degree < 6, otherwise min(degree, 255) - 5; self-loops add 1 to degree.
std::vector<std::uint8_t> FindHubHints(const Graph& g);

}  // namespace ravel

#endif  // RAVEL_CORE_INCLUDE_ALGORITHMS_HPP_
