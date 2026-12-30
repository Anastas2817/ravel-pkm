#include "allowed_cycles.hpp"

#include <stdexcept>
#include <vector>

#include <gtest/gtest.h>

namespace {

using ravel::AllowedCycles;
using ravel::RelationId;

// Nodes 0,1,2; relations: 0 -> 1 (id 0), 1 -> 2 (id 1), 2 -> 0 (id 2), type "rt".
// Canonical form of the triangle is {2, 0, 1} (max relation id first).
ravel::Graph MakeTriangleGraph() {
  ravel::Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, false);
  g.AddNode("A", "nt");
  g.AddNode("B", "nt");
  g.AddNode("C", "nt");
  g.AddRelation(0, 1, "rt");  // id 0
  g.AddRelation(1, 2, "rt");  // id 1
  g.AddRelation(2, 0, "rt");  // id 2
  return g;
}

TEST(AllowedCyclesTest, FromCyclesValidationContract) {
  ravel::Graph g = MakeTriangleGraph();
  g.AddRelationType("rt2", "#445566", ravel::Arrow::dashed, false, false);

  EXPECT_TRUE(AllowedCycles::FromCycles(g, {}).value().Cycles(g).empty());  // no marks is valid
  EXPECT_FALSE(AllowedCycles::FromCycles(g, {{99}}).has_value());
  EXPECT_FALSE(AllowedCycles::FromCycles(g, {{}}).has_value());      // empty inner
  EXPECT_FALSE(AllowedCycles::FromCycles(g, {{0}}).has_value());     // 0->1 not loop
  EXPECT_FALSE(AllowedCycles::FromCycles(g, {{2, 0}}).has_value());  // broken
  EXPECT_FALSE(AllowedCycles::FromCycles(g, {{0, 1, 99}}).has_value());

  // Duplicates are rejected: both exact and equal only up to cyclic shift.
  EXPECT_FALSE(AllowedCycles::FromCycles(g, {{0, 1, 2}, {0, 1, 2}}).has_value());
  EXPECT_FALSE(AllowedCycles::FromCycles(g, {{0, 1, 2}, {2, 0, 1}}).has_value());
  EXPECT_FALSE(AllowedCycles::FromCycles(g, {{1, 2, 0}, {0, 1, 2}}).has_value());

  // All ids alive, but one relation changed type: no longer a single-type loop.
  (void)g.ChangeRelation(1, "rt2", "");
  EXPECT_FALSE(AllowedCycles::FromCycles(g, {{0, 1, 2}}).has_value());

  // Soft-deleted (Restorable) relation is dead for HasRelation.
  ravel::Graph g2 = MakeTriangleGraph();
  g2.DeleteRelations({0});
  EXPECT_FALSE(AllowedCycles::FromCycles(g2, {{0, 1, 2}}).has_value());
}

TEST(AllowedCyclesTest, FromCyclesAccumulatesInvalidAndDuplicateMarks) {
  const ravel::Graph g = MakeTriangleGraph();
  // {{99}} and {{}} are invalid, while {0,1,2} repeated in two rotations forms one duplicate group.
  const auto res = AllowedCycles::FromCycles(g, {{99}, {}, {0, 1, 2}, {2, 0, 1}});
  ASSERT_FALSE(res.has_value());
  ASSERT_EQ(res.error().size(), 3u);
  EXPECT_EQ(res.error()[0].code, ravel::AllowedCycleErrorCode::InvalidCycle);
  EXPECT_EQ(res.error()[1].code, ravel::AllowedCycleErrorCode::InvalidCycle);
  EXPECT_EQ(res.error()[2].code, ravel::AllowedCycleErrorCode::DuplicateCycle);
}

TEST(AllowedCyclesTest, FromCyclesCanonicalizesAndSortsOuterList) {
  ravel::Graph g = MakeTriangleGraph();
  g.AddRelation(0, 0, "rt");  // id 3: self-loop on node 0, valid single-relation cycle

  const auto marks = AllowedCycles::FromCycles(g, {{3}, {1, 2, 0}}).value().Cycles(g);
  EXPECT_EQ(marks, (AllowedCycles::CycleList{{2, 0, 1}, {3}}));
}

TEST(AllowedCyclesTest, AddValidatesDeduplicatesAndKeepsSortedOrder) {
  ravel::Graph g = MakeTriangleGraph();
  g.AddRelation(0, 0, "rt");  // id 3: self-loop

  AllowedCycles marks;
  // First insert into empty, then larger canonical {3} after {2,0,1}: tail append path.
  marks.Add(g, {0, 1, 2});
  marks.Add(g, {3});
  EXPECT_EQ(marks.Cycles(g), (AllowedCycles::CycleList{{2, 0, 1}, {3}}));

  // Duplicate rotations of an existing cycle throw DomainError and leave state unchanged.
  const AllowedCycles before = marks;
  EXPECT_THROW(marks.Add(g, {1, 2, 0}), ravel::DomainError);
  EXPECT_THROW(marks.Add(g, {2, 0, 1}), ravel::DomainError);
  EXPECT_EQ(marks, before);

  // Invalid cycle in Add is rejected too (0->1->2 is not closed without 2->0).
  EXPECT_THROW(marks.Add(g, {0, 1}), ravel::DomainError);
  EXPECT_THROW(marks.Add(g, {}), ravel::DomainError);
  EXPECT_EQ(marks, before);

  // Non-tail insertion (canonical {1,0} < back) keeps sorted order: add a 4-node setup.
  ravel::Graph g2;
  g2.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g2.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, false);
  for (int i = 0; i < 4; ++i) {
    g2.AddNode("N", "nt");
  }
  g2.AddRelation(0, 1, "rt");  // id 0
  g2.AddRelation(1, 0, "rt");  // id 1: 2-cycle {0,1}, canonical {1,0}
  g2.AddRelation(2, 3, "rt");  // id 2
  g2.AddRelation(3, 2, "rt");  // id 3: 2-cycle {2,3}, canonical {3,2}
  AllowedCycles ordered;
  ordered.Add(g2, {3, 2});
  ordered.Add(g2, {0, 1});  // smaller than back: lower_bound branch
  EXPECT_EQ(ordered.Cycles(g2), (AllowedCycles::CycleList{{1, 0}, {3, 2}}));
}

TEST(AllowedCyclesTest, FilterHintsHidesMarkedCycleAndRetainsMark) {
  ravel::Graph g = MakeTriangleGraph();
  AllowedCycles marks;
  const AllowedCycles::CycleList initial = marks.FilterHints(g);
  ASSERT_EQ(initial.size(), 1U);

  marks.Add(g, initial.front());
  EXPECT_TRUE(marks.FilterHints(g).empty());
  // Mark survives repeated recomputation on an unchanged graph.
  EXPECT_TRUE(marks.FilterHints(g).empty());
  EXPECT_EQ(marks.Cycles(g).size(), 1U);
}

// Regression for the review scenario: adding a chord changes DFS entry point and emits
// the SAME cycle as {1, 2, 0} instead of {0, 1, 2}. The mark must survive both the chord
// and its removal (no wipe by mismatch with heuristic FindCycleHints output).
TEST(AllowedCyclesTest, FilterHintsSurvivesDfsShiftFromChordAndUndo) {
  ravel::Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, false);
  for (int i = 0; i < 4; ++i) {
    g.AddNode("N", "nt");
  }
  g.AddRelation(1, 2, "rt");  // id 0: 1 -> 2
  g.AddRelation(2, 3, "rt");  // id 1: 2 -> 3
  g.AddRelation(3, 1, "rt");  // id 2: 3 -> 1

  AllowedCycles marks;
  const AllowedCycles::CycleList hints = marks.FilterHints(g);
  ASSERT_EQ(hints.size(), 1U);
  marks.Add(g, hints.front());
  ASSERT_EQ(marks.Cycles(g), (AllowedCycles::CycleList{{2, 0, 1}}));
  ASSERT_TRUE(marks.FilterHints(g).empty());

  g.AddRelation(0, 2, "rt");  // id 3: chord 0 -> 2, DFS now enters via node 0 -> 2
  EXPECT_TRUE(marks.FilterHints(g).empty());
  EXPECT_EQ(marks.Cycles(g), (AllowedCycles::CycleList{{2, 0, 1}}));

  g.DeleteRelations({3});
  EXPECT_TRUE(marks.FilterHints(g).empty());
  EXPECT_EQ(marks.Cycles(g), (AllowedCycles::CycleList{{2, 0, 1}}));
}

// Regression for the crash path: deleting the LAST edge of the canonical cycle
// (cycle.back() == 2 here) must clean the mark, not throw DomainError from GetRelation.
TEST(AllowedCyclesTest, FilterHintsDropsMarkWhenLastEdgeDiesAndFireflyReturnsAfterRestore) {
  ravel::Graph g = MakeTriangleGraph();
  AllowedCycles marks;
  marks.Add(g, {0, 1, 2});
  ASSERT_EQ(marks.Cycles(g), (AllowedCycles::CycleList{{2, 0, 1}}));

  g.DeleteRelations({2});
  EXPECT_NO_THROW((void)marks.FilterHints(g));
  EXPECT_TRUE(marks.Cycles(g).empty());

  // In UI RefreshCycleHints runs on every action (ResyncScene), so by undo time the mark
  // has already been cleaned on the broken graph: undo restores edges, not the mark.
  g.RestoreRelations({2});
  const auto after_undo = marks.FilterHints(g);
  ASSERT_EQ(after_undo.size(), 1U);
  EXPECT_EQ(after_undo.front(), (std::vector<RelationId>{2, 0, 1}));
}

// Without an intermediate FilterHints on the broken graph (lazy cleanup), immediate
// delete+restore leaves all edges alive and the cycle intact: mark survives.
TEST(AllowedCyclesTest, ImmediateUndoWithoutIntermediatePullKeepsMark) {
  ravel::Graph g = MakeTriangleGraph();
  AllowedCycles marks;
  marks.Add(g, {0, 1, 2});
  g.DeleteRelations({0});
  g.RestoreRelations({0});
  EXPECT_TRUE(marks.FilterHints(g).empty());
  EXPECT_EQ(marks.Cycles(g), (AllowedCycles::CycleList{{2, 0, 1}}));
}

TEST(AllowedCyclesTest, FilterHintsDropsMarkWhenRelationChangesType) {
  ravel::Graph g = MakeTriangleGraph();
  g.AddRelationType("rt2", "#445566", ravel::Arrow::dashed, false, false);
  AllowedCycles marks;
  marks.Add(g, {0, 1, 2});

  (void)g.ChangeRelation(0, "rt2", "");  // all edges still alive, type loop broken
  EXPECT_NO_THROW((void)marks.FilterHints(g));
  EXPECT_TRUE(marks.Cycles(g).empty());
}

// Lazy contract: internal cycles_ may hold stale marks, Cycles(g) filters them on output
// without mutating the object; FilterHints is what actually erases them from cycles_.
TEST(AllowedCyclesTest, CyclesFiltersStaleOutputWithoutCleaningInternalState) {
  ravel::Graph g = MakeTriangleGraph();
  AllowedCycles marks;
  marks.Add(g, {0, 1, 2});

  g.DeleteRelations({2});
  EXPECT_TRUE(marks.Cycles(g).empty());
  // No FilterHints ran, so restoring the edge brings the still-stored mark back.
  g.RestoreRelations({2});
  EXPECT_EQ(marks.Cycles(g), (AllowedCycles::CycleList{{2, 0, 1}}));

  g.DeleteRelations({2});
  (void)marks.FilterHints(g);
  g.RestoreRelations({2});
  EXPECT_TRUE(marks.Cycles(g).empty());
}

// Non-simple closed walks (repeated vertex / repeated relation id) must be rejected
// both by FromCycles (expected error) and Add (DomainError), leaving state unchanged.
TEST(AllowedCyclesTest, RejectsNonSimpleClosedWalks) {
  ravel::Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, false);
  for (int i = 0; i < 4; ++i) {
    g.AddNode("N", "nt");
  }
  g.AddRelation(1, 2, "rt");  // id 0: B -> C
  g.AddRelation(2, 0, "rt");  // id 1: C -> A
  g.AddRelation(1, 3, "rt");  // id 2: B -> D
  g.AddRelation(3, 0, "rt");  // id 3: D -> A
  g.AddRelation(0, 1, "rt");  // id 4: A -> B (max id)
  g.AddRelation(0, 3, "rt");  // id 5: A -> D (second edge leaving A)

  // Same closed walk A->B->C->A->B->D->A in two shifts of 3: id 4 (the max id) occurs
  // twice, so rotation-based canonicalization alone used to give two different keys.
  const std::vector<RelationId> w1{4, 0, 1, 4, 2, 3};
  const std::vector<RelationId> w2{4, 2, 3, 4, 0, 1};
  EXPECT_FALSE(AllowedCycles::FromCycles(g, {w1}).has_value());
  EXPECT_FALSE(AllowedCycles::FromCycles(g, {w1, w2}).has_value());

  // Distinct relation ids, but start vertex A repeats: A->B->C->A->D->A.
  const std::vector<RelationId> eight{4, 0, 1, 5, 3};
  EXPECT_FALSE(AllowedCycles::FromCycles(g, {eight}).has_value());

  AllowedCycles marks;
  marks.Add(g, {3, 5});  // simple 2-cycle D -> A -> D (canonical {5, 3})
  const AllowedCycles before = marks;
  EXPECT_THROW(marks.Add(g, w1), ravel::DomainError);
  EXPECT_THROW(marks.Add(g, w2), ravel::DomainError);
  EXPECT_THROW(marks.Add(g, eight), ravel::DomainError);
  EXPECT_EQ(marks, before);
}

}  // namespace
