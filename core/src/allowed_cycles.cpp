#include "allowed_cycles.hpp"

#include "algorithms.hpp"

#include <algorithm>
#include <format>
#include <stdexcept>
#include <utility>

namespace ravel {

bool AllowedCycles::IsStale(const Graph& g, const Cycle& cycle) {
  if (cycle.empty()) {
    return true;
  }
  // Check liveness before GetRelation: GetRelation throws DomainError on dead ids.
  for (const RelationId id : cycle) {
    if (!g.HasRelation(id)) {
      return true;
    }
  }
  const Relation last = g.GetRelation(cycle.back());
  NodeId prev_to = last.to;
  for (const RelationId id : cycle) {
    const Relation cur = g.GetRelation(id);
    if (prev_to != cur.from || last.type != cur.type) {
      return true;
    }
    prev_to = cur.to;
  }
  return false;
}

bool AllowedCycles::IsSimple(const Graph& g, const Cycle& cycle) {
  if (cycle.empty()) {
    return false;
  }
  std::vector<NodeId> froms;
  froms.reserve(cycle.size());
  for (const RelationId id : cycle) {
    if (!g.HasRelation(id)) {
      return false;
    }
    froms.push_back(g.GetRelation(id).from);
  }
  std::ranges::sort(froms);
  // In a closed walk, equal relation ids share 'from', so pairwise distinct 'from'
  // vertices also guarantee pairwise distinct relation ids and visited vertices.
  return std::ranges::adjacent_find(froms) == froms.end();
}

AllowedCycles::CycleList AllowedCycles::WithoutStale(const Graph& g, const CycleList& source) {
  CycleList result;
  result.reserve(source.size());
  for (const Cycle& c : source) {
    if (!IsStale(g, c)) {
      result.push_back(c);
    }
  }
  return result;
}

void AllowedCycles::CanonicalizeInPlace(Cycle& cycle) {
  if (cycle.size() < 2) {
    return;
  }
  // Rotate so the largest (newest) relation id comes first; keep traversal order.
  const auto newest = std::max_element(cycle.begin(), cycle.end());
  std::rotate(cycle.begin(), newest, cycle.end());
}

AllowedCycles::CycleList AllowedCycles::Cycles(const Graph& g) const {
  return WithoutStale(g, cycles_);
}

std::expected<AllowedCycles, AllowedCycleErrors> AllowedCycles::FromCycles(const Graph& g,
                                                                           CycleList cycles) {
  AllowedCycleErrors errors;
  CycleList valid;
  valid.reserve(cycles.size());
  for (std::size_t i = 0; i < cycles.size(); ++i) {
    if (IsStale(g, cycles[i]) || !IsSimple(g, cycles[i])) {
      errors.push_back({AllowedCycleErrorCode::InvalidCycle,
                        std::format("allowed_cycles[{}] is empty, has dead relation id, or is not "
                                    "a simple closed path of one relation type",
                                    i),
                        cycles[i]});
      continue;
    }
    CanonicalizeInPlace(cycles[i]);
    valid.push_back(std::move(cycles[i]));
  }

  std::ranges::sort(valid);
  // Canonicalization collapses cyclic shifts of one cycle, so equal adjacent entries after
  // sorting catch both exact repeats and differently shifted copies of the same cycle.
  // Report one DuplicateCycle error per group of equal cycles.
  for (std::size_t i = 0; i < valid.size();) {
    std::size_t end = i + 1;
    while (end < valid.size() && valid[end] == valid[i]) {
      ++end;
    }
    if (end - i > 1) {
      errors.push_back({AllowedCycleErrorCode::DuplicateCycle,
                        std::format("duplicate cycle (canonical form starts with relation id {})",
                                    valid[i].front()),
                        valid[i]});
    }
    i = end;
  }

  if (!errors.empty()) {
    return std::unexpected(std::move(errors));
  }
  AllowedCycles result;
  result.cycles_ = std::move(valid);
  return result;
}

void AllowedCycles::Add(const Graph& g, const Cycle& cycle) {
  if (IsStale(g, cycle) || !IsSimple(g, cycle)) {
    throw DomainError(
        "AllowedCycles::Add cycle is empty, has dead relation id, or is not a simple "
        "closed path of one relation type");
  }
  Cycle canonical = cycle;
  CanonicalizeInPlace(canonical);
  // Common case (freshly completed cycle has the newest relation id): canonical form is
  // greater than all existing entries, so uniqueness and sorted order hold without search.
  if (cycles_.empty() || cycles_.back() < canonical) {
    cycles_.push_back(std::move(canonical));
    return;
  }
  const auto it = std::ranges::lower_bound(cycles_, canonical);
  if (it != cycles_.end() && *it == canonical) {
    throw DomainError("AllowedCycles::Add duplicate cycle");
  }
  cycles_.insert(it, std::move(canonical));
}

AllowedCycles::CycleList AllowedCycles::FilterHints(const Graph& g) {
  // Build the next state separately and commit via noexcept swap: bad_alloc from
  // WithoutStale (GetRelation copies Relation) or FindCycleHints leaves cycles_ unchanged.
  CycleList kept = WithoutStale(g, cycles_);

  CycleList actual = FindCycleHints(g);
  for (auto it = actual.begin(); it != actual.end();) {
    CanonicalizeInPlace(*it);
    if (std::ranges::binary_search(kept, *it)) {
      it = actual.erase(it);
    } else {
      ++it;
    }
  }
  cycles_.swap(kept);
  return actual;
}

}  // namespace ravel
