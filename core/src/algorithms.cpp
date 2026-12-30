#include "algorithms.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <ranges>
#include <string>
#include <utility>

namespace ravel {
namespace {

enum class Phase : std::uint8_t { Enter, Scan, Exit };
enum class VColor : std::uint8_t { Unvisited, Entered, Exited };

constexpr NodeId kNoParent = std::numeric_limits<NodeId>::max();

struct Frame {
  NodeId v;
  size_t next;
  Phase phase;
};

struct Arc {
  NodeId to;
  RelationId id;
};

using Adjacency = std::vector<std::vector<Arc>>;

// Groups live relations into per-type adjacency in a single pass; row `from`
// lists (to, relation id) arcs of that type.
std::map<std::string, Adjacency> BuildAdjacencyByType(const Graph& g) {
  std::map<std::string, Adjacency> by_type;
  g.ForEachLiveRelation([&by_type, &g](RelationId id, const Relation& rel) {
    if (g.ResolveRelation(rel.type).symmetric) {
      return true;
    }
    Adjacency& adj = by_type[rel.type];
    const NodeId needed = std::max(rel.from, rel.to) + 1;
    if (adj.size() < needed) {
      adj.resize(needed);
    }
    adj[rel.from].push_back({rel.to, id});
    return true;
  });
  return by_type;
}

// Back edge (v -> u) with u on the current DFS stack: collect the known ids
// of tree edges from u to v, reverse into traversal order, append back edge.
void HandleBackEdge(NodeId v, NodeId u, const std::vector<NodeId>& parent,
                    const std::vector<RelationId>& parent_edge, RelationId back_id,
                    std::vector<std::vector<RelationId>>& result) {
  std::vector<RelationId> hint;
  for (NodeId cur = v; cur != u; cur = parent[cur]) {
    hint.push_back(parent_edge[cur]);
  }
  std::reverse(hint.begin(), hint.end());
  hint.push_back(back_id);
  result.push_back(std::move(hint));
}

// Iterative DFS over one type-subgraph; back edges become cycle hints.
void ExploreFrom(const Adjacency& adj, NodeId s, std::vector<VColor>& color,
                 std::vector<NodeId>& parent, std::vector<RelationId>& parent_edge,
                 std::vector<std::vector<RelationId>>& result) {
  std::vector<Frame> stack;
  stack.push_back({s, 0, Phase::Enter});

  while (!stack.empty()) {
    Frame& f = stack.back();
    switch (f.phase) {
      case Phase::Enter:
        color[f.v] = VColor::Entered;
        f.phase = Phase::Scan;
        break;

      case Phase::Scan:
        if (f.next >= adj[f.v].size()) {
          f.phase = Phase::Exit;
          break;
        }
        if (const Arc arc = adj[f.v][f.next++]; color[arc.to] == VColor::Entered) {
          HandleBackEdge(f.v, arc.to, parent, parent_edge, arc.id, result);
        } else if (color[arc.to] == VColor::Unvisited) {
          parent[arc.to] = f.v;
          parent_edge[arc.to] = arc.id;
          stack.push_back({arc.to, 0, Phase::Enter});
        }
        break;

      case Phase::Exit:
        color[f.v] = VColor::Exited;
        stack.pop_back();
        break;
    }
  }
}

}  // namespace

std::vector<std::vector<RelationId>> FindCycleHints(const Graph& g) {
  const std::map<std::string, Adjacency> by_type = BuildAdjacencyByType(g);
  std::vector<std::vector<RelationId>> result;
  for (const std::string& key : g.relation_types() | std::views::keys) {
    if (g.ResolveRelation(key).symmetric) {
      continue;  // a cycle among symmetric relations is not an anomaly
    }
    const auto it = by_type.find(key);
    if (it == by_type.end()) {
      continue;
    }
    const Adjacency& adj = it->second;
    const NodeId n = static_cast<NodeId>(adj.size());
    std::vector<VColor> color(n, VColor::Unvisited);
    std::vector<NodeId> parent(n, kNoParent);
    std::vector<RelationId> parent_edge(n, 0);
    for (NodeId s = 0; s < n; ++s) {
      if (color[s] == VColor::Unvisited && !adj[s].empty()) {
        ExploreFrom(adj, s, color, parent, parent_edge, result);
      }
    }
  }
  return result;
}

constexpr std::size_t kShadowStart = 6;

std::vector<std::uint8_t> FindHubHints(const Graph& g) {
  const NodeId sz = g.NodeSlotCount();
  constexpr std::uint16_t kMaxDegree = std::numeric_limits<std::uint8_t>::max();
  std::vector<std::uint16_t> degree(sz, 0);
  g.ForEachLiveRelation([&degree](RelationId /*id*/, const Relation& r) {
    if (degree[r.from] < kMaxDegree) {
      ++degree[r.from];
    }
    if (r.to != r.from && degree[r.to] < kMaxDegree) {
      ++degree[r.to];
    }
    return true;
  });
  std::vector<std::uint8_t> result(sz, 0);
  for (NodeId i = 0; i < sz; ++i) {
    if (degree[i] >= kShadowStart) {
      result[i] = static_cast<std::uint8_t>(degree[i] - kShadowStart + 1);
    }
  }
  return result;
}

}  // namespace ravel
