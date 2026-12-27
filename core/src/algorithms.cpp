#include "algorithms.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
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

// Adjacency of the subgraph induced by one relation type: column `from`
// lists the `to` endpoints of its live relations of that type.
std::vector<std::vector<NodeId>> BuildAdjacency(const Graph& g, const std::string& key) {
  NodeId max_id = 0;
  bool found = false;
  g.ForEachLiveRelation([&key, &max_id, &found](const Relation& rel) {
    if (rel.type == key) {
      found = true;
      max_id = std::max({max_id, rel.from, rel.to});
    }
    return true;
  });
  if (!found) {
    return {};
  }

  std::vector<std::vector<NodeId>> adj(max_id + 1);
  g.ForEachLiveRelation([&key, &adj](const Relation& rel) {
    if (rel.type == key) {
      adj[rel.from].push_back(rel.to);
    }
    return true;
  });
  return adj;
}

// Back edge (v -> u) with u on the current DFS stack: walk tree edges from
// v back to u, reverse into traversal order, and append the closing edge.
void HandleBackEdge(const Graph& g, const std::string& key, NodeId v, NodeId u,
                    const std::vector<NodeId>& parent,
                    std::vector<std::vector<RelationId>>& result) {
  std::vector<RelationId> hint;
  for (NodeId cur = v; cur != u; cur = parent[cur]) {
    const auto id = g.ResolveRelationId(parent[cur], cur, key);
    if (!id) {
      return;
    }
    hint.push_back(*id);
  }
  std::reverse(hint.begin(), hint.end());

  const auto back_id = g.ResolveRelationId(v, u, key);
  if (!back_id) {
    return;
  }
  hint.push_back(*back_id);
  result.push_back(std::move(hint));
}

// Iterative DFS over one type-subgraph; back edges become cycle hints.
void ExploreFrom(const Graph& g, const std::string& key,
                 const std::vector<std::vector<NodeId>>& adj, NodeId s, std::vector<VColor>& color,
                 std::vector<NodeId>& parent, std::vector<std::vector<RelationId>>& result) {
  std::vector<Frame> stack;
  stack.reserve(adj.size());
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
        if (const NodeId u = adj[f.v][f.next++]; color[u] == VColor::Entered) {
          HandleBackEdge(g, key, f.v, u, parent, result);
        } else if (color[u] == VColor::Unvisited) {
          parent[u] = f.v;
          stack.push_back({u, 0, Phase::Enter});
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
  std::vector<std::vector<RelationId>> result;
  for (const std::string& key : g.ontology_relation() | std::views::keys) {
    if (g.ResolveRelation(key).symmetric) {
      continue;  // a cycle among symmetric relations is not an anomaly
    }
    const std::vector<std::vector<NodeId>> adj = BuildAdjacency(g, key);
    const NodeId n = static_cast<NodeId>(adj.size());
    std::vector<VColor> color(n, VColor::Unvisited);
    std::vector<NodeId> parent(n, kNoParent);
    for (NodeId s = 0; s < n; ++s) {
      if (color[s] == VColor::Unvisited) {
        ExploreFrom(g, key, adj, s, color, parent, result);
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
  g.ForEachLiveRelation([&degree](const Relation& r) {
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
