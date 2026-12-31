// Structural fuzz target: sequences of Graph domain operations on a live session.
//
// Input bytes drive Add/Change/Move/Delete/Restore on a small pre-populated graph.
// DomainError is an expected outcome (validation rejected the operation atomically)
// and the scenario continues. Internal Graph::CheckInvariants() asserts structural
// invariants after every mutating public call (assertions enabled via -UNDEBUG in
// fuzz/CMakeLists.txt even when the configuration defines NDEBUG).
// As a cross-check, opcode 9 verifies ToSnapshot() -> FromSnapshot() -> ToSnapshot()
// identity on the live state and exercises both advisors.

#include "algorithms.hpp"
#include "domain_error.hpp"
#include "graph.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <set>
#include <vector>

namespace {

class ByteReader {
 public:
  ByteReader(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {
  }

  bool HasNext() const noexcept {
    return pos_ < size_;
  }

  std::uint8_t Next() noexcept {
    return pos_ < size_ ? data_[pos_++] : 0;
  }

  std::uint16_t Next16() noexcept {
    const std::uint16_t lo = Next();
    const std::uint16_t hi = Next();
    return static_cast<std::uint16_t>(lo | static_cast<std::uint16_t>(hi << 8));
  }

 private:
  const std::uint8_t* data_;
  std::size_t size_;
  std::size_t pos_ = 0;
};

constexpr ravel::NodeId kMaxScanSlots = 64;
constexpr std::size_t kMaxSteps = 256;

ravel::Graph MakeSeedGraph() {
  ravel::Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddNodeType("nt2", "#556677", ravel::Shape::oval, "#8899aa");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, false);
  g.AddRelationType("rs", "#556677", ravel::Arrow::dashed, true, false);
  g.AddRelationType("rt2", "#8899aa", ravel::Arrow::dotted, false, true);
  for (int i = 0; i < 6; ++i) {
    (void)g.AddNode("seed", "nt");
  }
  (void)g.AddRelation(0, 1, "rt");
  (void)g.AddRelation(1, 2, "rt");
  (void)g.AddRelation(2, 0, "rt");
  (void)g.AddRelation(0, 3, "rs");
  (void)g.AddRelation(4, 4, "rt");
  return g;
}

const char* PickNodeType(ByteReader& r) {
  constexpr const char* kTypes[] = {"nt", "nt2", "missing"};
  return kTypes[r.Next() % 3];
}

const char* PickRelationType(ByteReader& r) {
  constexpr const char* kTypes[] = {"rt", "rs", "rt2", "missing"};
  return kTypes[r.Next() % 4];
}

double PickSize(ByteReader& r) {
  switch (r.Next() % 8) {
    case 0:
      return 0.0;
    case 1:
      return -1.0;
    case 2:
      return std::numeric_limits<double>::infinity();
    case 3:
      return std::numeric_limits<double>::quiet_NaN();
    case 4:
      return 2.5;
    case 5:
      return 0.25;
    default:
      return 1.0;
  }
}

double PickCoordinate(ByteReader& r) {
  if (r.Next() % 16 == 0) {
    return std::numeric_limits<double>::quiet_NaN();
  }
  return static_cast<double>(r.Next() % 200) - 100.0;
}

std::string MakeToken(ByteReader& r) {
  const std::size_t len = r.Next() % 28;
  std::string out;
  out.reserve(len);
  for (std::size_t i = 0; i < len; ++i) {
    out.push_back(static_cast<char>('a' + (r.Next() % 5)));
  }
  return out;
}

template <typename T>
std::set<T> SubsetByMask(std::uint16_t mask, const std::set<T>& pool) {
  std::set<T> out;
  std::size_t bit = 0;
  for (const T& id : pool) {
    if (bit >= 16) {
      break;
    }
    if (((mask >> bit) & 1U) != 0) {
      out.insert(id);
    }
    ++bit;
  }
  return out;
}

std::set<ravel::NodeId> RawNodeMask(std::uint16_t mask) {
  std::set<ravel::NodeId> out;
  for (ravel::NodeId i = 0; i < 16; ++i) {
    if (((mask >> i) & 1U) != 0) {
      out.insert(i);
    }
  }
  return out;
}

std::set<ravel::RelationId> RawRelationMask(std::uint16_t mask) {
  std::set<ravel::RelationId> out;
  for (ravel::RelationId i = 0; i < 16; ++i) {
    if (((mask >> i) & 1U) != 0) {
      out.insert(i);
    }
  }
  return out;
}

std::set<ravel::NodeId> LiveNodes(const ravel::Graph& g) {
  std::set<ravel::NodeId> out;
  const ravel::NodeId limit = std::min(g.NodeSlotCount(), kMaxScanSlots);
  for (ravel::NodeId i = 0; i < limit; ++i) {
    if (g.HasNode(i)) {
      out.insert(i);
    }
  }
  return out;
}

std::set<ravel::RelationId> LiveRelations(const ravel::Graph& g) {
  std::set<ravel::RelationId> out;
  const ravel::RelationId limit = std::min(g.RelationSlotCount(), kMaxScanSlots);
  for (ravel::RelationId i = 0; i < limit; ++i) {
    if (g.HasRelation(i)) {
      out.insert(i);
    }
  }
  return out;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  ByteReader r(data, size);
  ravel::Graph g = MakeSeedGraph();
  // Exact mirrors of Restorable slots, maintained from successful Delete/Restore results.
  std::set<ravel::NodeId> restorable_nodes;
  std::set<ravel::RelationId> restorable_rels;

  for (std::size_t step = 0; step < kMaxSteps && r.HasNext(); ++step) {
    const std::uint8_t op = r.Next() % 10;
    try {
      switch (op) {
        case 0:
          (void)g.AddNode(MakeToken(r), PickNodeType(r), MakeToken(r), PickSize(r),
                          {PickCoordinate(r), PickCoordinate(r)});
          break;
        case 1:
          (void)g.AddRelation(r.Next() % 20, r.Next() % 20, PickRelationType(r), MakeToken(r));
          break;
        case 2:
          (void)g.ChangeNode(r.Next() % 20, MakeToken(r), PickNodeType(r), MakeToken(r),
                             PickSize(r));
          break;
        case 3:
          (void)g.ChangeRelation(r.Next() % 32, PickRelationType(r), MakeToken(r));
          break;
        case 4:
          (void)g.MoveNode(r.Next() % 20, {PickCoordinate(r), PickCoordinate(r)});
          break;
        case 5: {
          const bool from_live = (r.Next() & 1U) != 0;
          const std::set<ravel::NodeId> nodes =
              from_live ? SubsetByMask(r.Next16(), LiveNodes(g)) : RawNodeMask(r.Next16());
          const auto removed = g.Delete(nodes, {});
          restorable_rels.insert(removed.begin(), removed.end());
          restorable_nodes.insert(nodes.begin(), nodes.end());
          break;
        }
        case 6: {
          const bool from_live = (r.Next() & 1U) != 0;
          const std::set<ravel::RelationId> rels =
              from_live ? SubsetByMask(r.Next16(), LiveRelations(g)) : RawRelationMask(r.Next16());
          const auto removed = g.Delete({}, rels);
          restorable_rels.insert(removed.begin(), removed.end());
          break;
        }
        case 7: {
          const std::set<ravel::NodeId> nodes = SubsetByMask(r.Next16(), LiveNodes(g));
          const std::set<ravel::RelationId> rels = SubsetByMask(r.Next16(), LiveRelations(g));
          const auto removed = g.Delete(nodes, rels);
          restorable_rels.insert(removed.begin(), removed.end());
          restorable_nodes.insert(nodes.begin(), nodes.end());
          break;
        }
        case 8: {
          std::set<ravel::NodeId> nodes = SubsetByMask(r.Next16(), restorable_nodes);
          std::set<ravel::RelationId> rels = SubsetByMask(r.Next16(), restorable_rels);
          if (r.Next() % 4 == 0) {
            // Occasionally mix an arbitrary (possibly non-Restorable) id into the batch.
            const std::uint8_t extra_node = static_cast<std::uint8_t>(r.Next() % 20);
            const std::uint8_t extra_rel = static_cast<std::uint8_t>(r.Next() % 32);
            nodes.insert(extra_node);
            rels.insert(extra_rel);
          }
          g.Restore(nodes, rels);
          for (const ravel::NodeId id : nodes) {
            restorable_nodes.erase(id);
          }
          for (const ravel::RelationId id : rels) {
            restorable_rels.erase(id);
          }
          break;
        }
        case 9: {
          const ravel::GraphSnapshot snapshot = g.ToSnapshot();
          const auto rebuilt = ravel::Graph::FromSnapshot(snapshot);
          if (!rebuilt || rebuilt->ToSnapshot() != snapshot) {
            std::abort();  // Live persistent state must survive snapshot round-trip.
          }
          (void)ravel::FindCycleHints(g);
          (void)ravel::FindHubHints(g);
          break;
        }
        default:
          break;
      }
    } catch (const ravel::DomainError&) {
      // Rejected by domain validation: state unchanged, continue the sequence.
    }
  }
  return 0;
}
