#include "graph.hpp"

#include <cstddef>
#include <cstdlib>
#include <new>
#include <set>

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

}  // namespace

void* operator new(std::size_t size) {
  if (!IsContainerProxyAlloc(size) && g_fail_after >= 0) {
    if (g_fail_after == 0) {
      // Disarm before throwing so unwinding/throw internals never fail again.
      g_fail_after = -1;
      throw std::bad_alloc();
    }
    --g_fail_after;
  }
  void* ptr = std::malloc(size == 0 ? 1 : size);
  if (ptr == nullptr) {
    throw std::bad_alloc();
  }
  return ptr;
}

void* operator new[](std::size_t size) {
  return ::operator new(size);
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
