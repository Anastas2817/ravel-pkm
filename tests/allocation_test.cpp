#include "allowed_cycles.hpp"
#include "graph.hpp"

#include <cstddef>
#include <cstdlib>
#include <new>
#include <optional>
#include <set>
#include <type_traits>
#include <vector>
#ifdef _MSC_VER
#include <malloc.h>
#endif

#include <gtest/gtest.h>

namespace {

thread_local std::ptrdiff_t g_fail_after = -1;

// Arms a single allocation failure after fail_after successful counted allocations.
class FailAllocScope {
 public:
  explicit FailAllocScope(std::ptrdiff_t fail_after) noexcept {
    g_fail_after = fail_after;
  }
  ~FailAllocScope() {
    g_fail_after = -1;
  }
  FailAllocScope(const FailAllocScope&) = delete;
  FailAllocScope& operator=(const FailAllocScope&) = delete;
};

bool IsContainerProxyAlloc(std::size_t size) {
#ifdef _MSC_VER
  // MSVC Debug STL declares vector() noexcept, yet default-constructing a vector
  // allocates a 16-byte _Container_proxy; failing that allocation inside noexcept
  // would call std::terminate instead of propagating bad_alloc to our test.
  return size == 16;
#else
  (void)size;
  return false;
#endif
}

constexpr ravel::NodeId kCenterId = 0;

// Center node 0 has 5 edges to leaves 1..5 plus a self-loop; cascade Delete leaves
// all 6 relations Restorable and removes center from access_. Restoring all 6 back
// grows center's adjacency vector from capacity 0 to size 6.
ravel::Graph MakeScenario(std::set<ravel::RelationId>& restored_rels) {
  ravel::Graph g;
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  g.AddRelationType("link", "#4a90d9", ravel::Arrow::solid, false, false);
  for (int i = 0; i < 6; ++i) {
    g.AddNode("n", "model");
  }
  for (ravel::NodeId leaf = 1; leaf <= 5; ++leaf) {
    g.AddRelation(kCenterId, leaf, "link");
  }
  g.AddRelation(kCenterId, kCenterId, "link");  // self-loop
  g.AddRelation(1, 2, "link");                  // stays alive during cascade
  restored_rels = g.Delete({kCenterId}, {});
  EXPECT_EQ(restored_rels.size(), 6U);
  return g;
}

void* AlignedAllocate(std::size_t size, std::size_t alignment) noexcept {
  if (alignment < sizeof(void*)) {
    alignment = sizeof(void*);
  }
  const std::size_t base = size == 0 ? 1 : size;
  const std::size_t rounded = ((base + alignment - 1) / alignment) * alignment;
#ifdef _MSC_VER
  return _aligned_malloc(rounded, alignment);
#else
  return std::aligned_alloc(alignment, rounded);
#endif
}

void FreeAligned(void* ptr) noexcept {
#ifdef _MSC_VER
  _aligned_free(ptr);
#else
  std::free(ptr);
#endif
}

void* ThrowingAllocate(std::size_t size, std::size_t alignment) {
  if (!IsContainerProxyAlloc(size) && g_fail_after >= 0) {
    if (g_fail_after == 0) {
      // Disarm before throwing so unwinding/throw internals never fail again.
      g_fail_after = -1;
      throw std::bad_alloc();
    }
    --g_fail_after;
  }
  void* ptr = alignment == 0 ? std::malloc(size == 0 ? 1 : size) : AlignedAllocate(size, alignment);
  if (ptr == nullptr) {
    throw std::bad_alloc();
  }
  return ptr;
}

}  // namespace

// These overloads replace global new/delete process-wide in ravel_tests. Every
// allocation form must use malloc/aligned_alloc and every delete form free:
// mixing unoverridden (A)San operator new(nothrow) with our sized delete(free)
// triggers ASan alloc-dealloc-mismatch inside libstdc++ temporary buffers.
// Only throwing forms advance the fault-injection counter.

void* operator new(std::size_t size) {
  return ThrowingAllocate(size, 0);
}

void* operator new[](std::size_t size) {
  return ThrowingAllocate(size, 0);
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
  return std::malloc(size == 0 ? 1 : size);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
  return std::malloc(size == 0 ? 1 : size);
}

void* operator new(std::size_t size, std::align_val_t alignment) {
  return ThrowingAllocate(size, static_cast<std::size_t>(alignment));
}

void* operator new[](std::size_t size, std::align_val_t alignment) {
  return ThrowingAllocate(size, static_cast<std::size_t>(alignment));
}

void* operator new(std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept {
  return AlignedAllocate(size, static_cast<std::size_t>(alignment));
}

void* operator new[](std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept {
  return AlignedAllocate(size, static_cast<std::size_t>(alignment));
}

void operator delete(void* ptr) noexcept {
  std::free(ptr);
}

void operator delete[](void* ptr) noexcept {
  std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept {
  std::free(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept {
  std::free(ptr);
}

void operator delete(void* ptr, const std::nothrow_t&) noexcept {
  std::free(ptr);
}

void operator delete[](void* ptr, const std::nothrow_t&) noexcept {
  std::free(ptr);
}

void operator delete(void* ptr, std::align_val_t) noexcept {
  FreeAligned(ptr);
}

void operator delete[](void* ptr, std::align_val_t) noexcept {
  FreeAligned(ptr);
}

void operator delete(void* ptr, std::size_t, std::align_val_t) noexcept {
  FreeAligned(ptr);
}

void operator delete[](void* ptr, std::size_t, std::align_val_t) noexcept {
  FreeAligned(ptr);
}

void operator delete(void* ptr, std::align_val_t, const std::nothrow_t&) noexcept {
  FreeAligned(ptr);
}

void operator delete[](void* ptr, std::align_val_t, const std::nothrow_t&) noexcept {
  FreeAligned(ptr);
}

TEST(GraphRestoreAllocation, BadAllocLeavesGraphUnchangedAtEveryAllocationIndex) {
  std::set<ravel::RelationId> rel_ids;
  std::set<ravel::RelationId> baseline_rels;
  ravel::Graph baseline = MakeScenario(baseline_rels);
  baseline.Restore({kCenterId}, baseline_rels);
  const ravel::GraphSnapshot clean_target = baseline.ToSnapshot();

  std::size_t injected_failures = 0;
  // Sweep every allocation index until Restore completes with fail_after armed.
  for (std::ptrdiff_t fail_at = 0; fail_at < 500; ++fail_at) {
    ravel::Graph g = MakeScenario(rel_ids);
    const ravel::Graph before = g;
    const ravel::GraphSnapshot snapshot_before = g.ToSnapshot();

    bool completed = false;
    bool caught_bad_alloc = false;
    {
      const FailAllocScope scope(fail_at);
      try {
        g.Restore({kCenterId}, rel_ids);
        completed = true;
      } catch (const std::bad_alloc&) {
        caught_bad_alloc = true;
      }
    }

    if (completed) {
      EXPECT_EQ(g.ToSnapshot(), clean_target);
      break;
    }
    ASSERT_TRUE(caught_bad_alloc);
    ++injected_failures;

    // Strong guarantee: observable state is unchanged after catching bad_alloc.
    EXPECT_TRUE(g.SessionEqual(before)) << "SessionEqual changed at fail_at=" << fail_at;
    EXPECT_EQ(g.ToSnapshot(), snapshot_before) << "ToSnapshot changed at fail_at=" << fail_at;

    // Graph remains consistent and usable: a clean Restore reaches baseline.
    g.Restore({kCenterId}, rel_ids);
    EXPECT_EQ(g.ToSnapshot(), clean_target) << "clean Restore diverged at fail_at=" << fail_at;
  }
  EXPECT_GT(injected_failures, 5U);
}

namespace {

// Relations: 0:0->1, 1:1->2, 2:2->0 (triangle), 3:0->0 (self-loop, id 3).
ravel::Graph MakeCycleGraph() {
  ravel::Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, false);
  for (int i = 0; i < 3; ++i) {
    g.AddNode("n", "nt");
  }
  g.AddRelation(0, 1, "rt");
  g.AddRelation(1, 2, "rt");
  g.AddRelation(2, 0, "rt");
  g.AddRelation(0, 0, "rt");
  return g;
}

}  // namespace

TEST(AllowedCyclesAllocation, BadAllocInAddLeavesMarksUnchanged) {
  const ravel::Graph g = MakeCycleGraph();
  struct Case {
    std::vector<ravel::RelationId> existing;
    std::vector<ravel::RelationId> incoming;
  };
  // Case 1: push_back tail path ({3} > {2,0,1}); case 2: insert at lower_bound ({2,0,1} < {3}).
  for (const Case& c : std::vector<Case>{{{2, 0, 1}, {3}}, {{3}, {0, 1, 2}}}) {
    ravel::AllowedCycles clean;
    clean.Add(g, c.existing);
    ravel::AllowedCycles expected = clean;
    expected.Add(g, c.incoming);

    std::size_t injected = 0;
    for (std::ptrdiff_t fail_at = 0; fail_at < 100; ++fail_at) {
      ravel::AllowedCycles marks = clean;
      const ravel::AllowedCycles before = marks;
      bool completed = false;
      bool caught = false;
      {
        const FailAllocScope scope(fail_at);
        try {
          marks.Add(g, c.incoming);
          completed = true;
        } catch (const std::bad_alloc&) {
          caught = true;
        }
      }
      if (completed) {
        EXPECT_TRUE(marks == expected);
        break;
      }
      ASSERT_TRUE(caught);
      ++injected;
      EXPECT_TRUE(marks == before) << "Add mutated marks at fail_at=" << fail_at;
      marks.Add(g, c.incoming);
      EXPECT_TRUE(marks == expected);
    }
    EXPECT_GT(injected, 1U);
  }
}

TEST(AllowedCyclesAllocation, BadAllocInFilterHintsLeavesMarksUnchanged) {
  ravel::Graph g = MakeCycleGraph();
  ravel::AllowedCycles base;
  base.Add(g, {0, 1, 2});
  base.Add(g, {3});
  g.DeleteRelations({3});  // make mark {3} stale so cleanup has work to do

  ravel::AllowedCycles reference = base;
  const auto clean_hints = reference.FilterHints(g);
  const auto clean_cycles = reference.Cycles(g);

  std::size_t injected = 0;
  for (std::ptrdiff_t fail_at = 0; fail_at < 500; ++fail_at) {
    ravel::AllowedCycles marks = base;
    const ravel::AllowedCycles before = marks;
    bool completed = false;
    bool caught = false;
    ravel::AllowedCycles::CycleList hints;
    {
      const FailAllocScope scope(fail_at);
      try {
        hints = marks.FilterHints(g);
        completed = true;
      } catch (const std::bad_alloc&) {
        caught = true;
      }
    }
    if (completed) {
      EXPECT_EQ(hints, clean_hints);
      EXPECT_EQ(marks.Cycles(g), clean_cycles);
      break;
    }
    ASSERT_TRUE(caught);
    ++injected;
    // Raw cycles_ (including the still-uncleaned stale mark) must be untouched.
    EXPECT_TRUE(marks == before) << "FilterHints mutated marks at fail_at=" << fail_at;
  }
  EXPECT_GT(injected, 5U);
}

namespace {

// Sweeps allocation indices until op completes under an armed failure. The op lambda
// must perform ONLY the domain call (no snapshot serialization afterwards): all
// ToSnapshot() comparisons and the clean retry run after FailAllocScope disarms.
template <typename MakeGraph, typename Op>
void ExpectStrongGuaranteeOnBadAlloc(MakeGraph&& make_graph, Op&& op,
                                     std::ptrdiff_t max_index = 500, std::size_t min_injected = 1) {
  using Result = std::invoke_result_t<Op, ravel::Graph&>;
  static_assert(!std::is_void_v<Result>);

  ravel::Graph clean_graph = make_graph();
  const Result clean_result = op(clean_graph);
  const ravel::GraphSnapshot clean_snapshot = clean_graph.ToSnapshot();

  std::size_t injected = 0;
  for (std::ptrdiff_t fail_at = 0; fail_at < max_index; ++fail_at) {
    ravel::Graph g = make_graph();
    const ravel::Graph before = g;
    const ravel::GraphSnapshot snapshot_before = g.ToSnapshot();

    // Pre-construct result and use move-assignment (noexcept pointer swap on MSVC/libstdc++):
    // optional::emplace would invoke std::set's move CONSTRUCTOR, which allocates a fresh
    // head sentinel AFTER op(g) already mutated the graph and commits.
    Result result{};
    bool completed = false;
    bool caught = false;
    {
      const FailAllocScope scope(fail_at);
      try {
        result = op(g);
        completed = true;
      } catch (const std::bad_alloc&) {
        caught = true;
      }
    }

    if (completed) {
      EXPECT_EQ(result, clean_result);
      EXPECT_EQ(g.ToSnapshot(), clean_snapshot);
      break;
    }
    ASSERT_TRUE(caught) << "expected std::bad_alloc at fail_at=" << fail_at;
    ++injected;
    EXPECT_TRUE(g.SessionEqual(before)) << "SessionEqual changed at fail_at=" << fail_at;
    EXPECT_EQ(g.ToSnapshot(), snapshot_before) << "ToSnapshot changed at fail_at=" << fail_at;

    const Result retry_result = op(g);
    EXPECT_EQ(retry_result, clean_result) << "clean retry diverged at fail_at=" << fail_at;
    EXPECT_EQ(g.ToSnapshot(), clean_snapshot)
        << "clean retry snapshot diverged at fail_at=" << fail_at;
  }
  EXPECT_GE(injected, min_injected);
}

ravel::Graph MakeOntologyBase(int node_count) {
  ravel::Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddNodeType("nt2", "#556677", ravel::Shape::oval, "#8899aa");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, false);
  g.AddRelationType("rt2", "#556677", ravel::Arrow::dashed, true, false);
  for (int i = 0; i < node_count; ++i) {
    g.AddNode("node", "nt");
  }
  return g;
}

}  // namespace

TEST(GraphAddNodeAllocation, BadAllocDuringReserveAndInsertLeavesGraphUnchanged) {
  // node_count=1 keeps spare vector capacity; node_count=4 forces ReserveNode growth.
  for (const int node_count : {1, 4}) {
    const ravel::Graph base = MakeOntologyBase(node_count);
    const std::string long_title(80, 't');
    const std::string long_desc(90, 'd');
    ExpectStrongGuaranteeOnBadAlloc(
        [&base] { return base; },
        [&](ravel::Graph& g) { return g.AddNode(long_title, "nt2", long_desc, 2.5, {7.0, -3.0}); },
        100, 3);
  }
}

TEST(GraphAddRelationAllocation, BadAllocInReserveRelationAndReserveAccessIsAtomic) {
  struct Case {
    ravel::Graph base;
    ravel::NodeId from;
    ravel::NodeId to;
  };
  std::vector<Case> cases;

  // Fresh endpoints without access_ keys: commit inserts new map nodes.
  cases.push_back({MakeOntologyBase(6), 4, 5});

  // Full access_[0] vector and full relations_ capacity force copy+reserve in ReserveAccess.
  {
    ravel::Graph base = MakeOntologyBase(8);
    for (ravel::NodeId to = 1; to <= 4; ++to) {
      (void)base.AddRelation(0, to, "rt");
    }
    cases.push_back({base, 0, 5});
  }

  // Self-loop skips the second prepare/commit path.
  cases.push_back({MakeOntologyBase(6), 2, 2});

  for (const Case& c : cases) {
    const std::string desc(80, 'x');
    ExpectStrongGuaranteeOnBadAlloc(
        [&c] { return c.base; },
        [&](ravel::Graph& g) { return g.AddRelation(c.from, c.to, "rt", desc); }, 200, 2);
  }
}

TEST(GraphDeleteAllocation, BadAllocDuringCascadeBuildLeavesGraphUnchanged) {
  ravel::Graph base = MakeOntologyBase(8);
  (void)base.AddRelation(0, 1, "rt");
  (void)base.AddRelation(0, 2, "rt");
  (void)base.AddRelation(1, 2, "rt");
  (void)base.AddRelation(2, 3, "rt2");
  (void)base.AddRelation(3, 0, "rt");
  (void)base.AddRelation(0, 0, "rt");
  (void)base.AddRelation(4, 5, "rt");
  (void)base.AddRelation(5, 4, "rt2");
  (void)base.AddRelation(6, 7, "rt");

  // Mixed node cascade + explicit relation not incident to deleted nodes.
  ExpectStrongGuaranteeOnBadAlloc([&base] { return base; },
                                  [](ravel::Graph& g) { return g.Delete({0, 4}, {8}); }, 500, 3);

  // Relations-only deletion exercises pure set result construction.
  ExpectStrongGuaranteeOnBadAlloc(
      [&base] { return base; }, [](ravel::Graph& g) { return g.Delete({}, {0, 1, 3, 8}); }, 500, 3);
}

TEST(GraphChangeAllocation, BadAllocInStringReassignmentLeavesEntityUnchanged) {
  const ravel::Graph base_with_rel = [] {
    ravel::Graph g = MakeOntologyBase(3);
    (void)g.AddRelation(0, 1, "rt", "initial description value");
    return g;
  }();
  const std::string long_title(90, 'n');
  const std::string long_desc(100, 'd');

  ExpectStrongGuaranteeOnBadAlloc(
      [&base_with_rel] { return base_with_rel; },
      [&](ravel::Graph& g) { return g.ChangeNode(0, long_title, "nt2", long_desc, 4.5); }, 100, 1);

  ExpectStrongGuaranteeOnBadAlloc(
      [&base_with_rel] { return base_with_rel; },
      [&](ravel::Graph& g) { return g.ChangeRelation(0, "rt2", long_desc); }, 100, 1);
}

TEST(GraphOntologyAllocation, BadAllocInAddTypeLeavesOntologyUnchanged) {
  const ravel::Graph base = MakeOntologyBase(2);
  const std::string color = "#a1b2c3";
  const std::string frame = "#d4e5f6";
  const std::string node_name = "fresh_node_type";
  const std::string rel_name = "fresh_relation_type";

  ExpectStrongGuaranteeOnBadAlloc([&base] { return base; },
                                  [&](ravel::Graph& g) {
                                    g.AddNodeType(node_name, color, ravel::Shape::rounded_rect,
                                                  frame);
                                    return 0;
                                  },
                                  100, 1);

  ExpectStrongGuaranteeOnBadAlloc([&base] { return base; },
                                  [&](ravel::Graph& g) {
                                    g.AddRelationType(rel_name, color, ravel::Arrow::dotted, true,
                                                      true);
                                    return 0;
                                  },
                                  100, 1);
}

TEST(GraphFromSnapshotAllocation, BadAllocDuringRebuildThrowsWithoutPartialResult) {
  ravel::Graph source = MakeOntologyBase(8);
  (void)source.AddRelation(0, 1, "rt", "edge description one");
  (void)source.AddRelation(2, 4, "rt2", "edge description two");
  (void)source.AddRelation(5, 6, "rt");
  // Leave holes in node and relation slot sequences and dead endpoints behind.
  (void)source.Delete({3}, {});
  (void)source.DeleteRelations({0});
  (void)source.AddRelation(6, 7, "rt", "tail edge with a long description string");
  const ravel::GraphSnapshot snapshot = source.ToSnapshot();

  ravel::Graph holder = MakeOntologyBase(1);
  ExpectStrongGuaranteeOnBadAlloc(
      [&holder] { return holder; },
      [&](ravel::Graph&) { return ravel::Graph::FromSnapshot(snapshot).value().NodeSlotCount(); },
      2000, 10);
  // Full content round-trips and input snapshot is never modified by failed calls.
  EXPECT_EQ(ravel::Graph::FromSnapshot(snapshot).value().ToSnapshot(), snapshot);
  EXPECT_EQ(source.ToSnapshot(), snapshot);
}
