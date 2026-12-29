#include "allowed_cycles.hpp"
#include "graph.hpp"

#include <cstddef>
#include <cstdlib>
#include <new>
#include <set>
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
  // Case 1: push_back tail path ({5}->{3} larger); case 2: insert at lower_bound ({2,0,1} < {3}).
  for (const Case c : std::vector<Case>{{{2, 0, 1}, {3}}, {{3}, {0, 1, 2}}}) {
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
