#include "allowed_cycles.hpp"

#include <algorithm>
#include <vector>

#include <gtest/gtest.h>

namespace {

using ravel::AllowedCycles;
using ravel::RelationId;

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

TEST(AllowedCyclesTest, FromCyclesFiltersDeadRelationsSortsOuterKeepsInnerOrder) {
  ravel::Graph g = MakeTriangleGraph();
  // Порядок рёбер внутри {1, 2, 0} — порядок обхода, его трогать нельзя.
  const auto filtered = AllowedCycles::FromCycles(g, {{2, 0}, {99}, {1, 2, 0}, {0}}).Cycles();
  EXPECT_EQ(filtered, (AllowedCycles::CycleList{{0}, {1, 2, 0}, {2, 0}}));

  // Ребро существует в слотах, но не живое (Restorable): HasRelation даёт false.
  g.DeleteRelations({0});
  EXPECT_TRUE(AllowedCycles::FromCycles(g, {{0}, {0, 1}}).Cycles().empty());
  EXPECT_EQ(AllowedCycles::FromCycles(g, {{1, 2}}).Cycles(), (AllowedCycles::CycleList{{1, 2}}));
}

TEST(AllowedCyclesTest, AddDeduplicatesExactSequence) {
  AllowedCycles marks;
  marks.Add({0, 1, 2});
  marks.Add({0, 1, 2});
  marks.Add({0, 2, 1});
  EXPECT_EQ(marks.Cycles(), (AllowedCycles::CycleList{{0, 1, 2}, {0, 2, 1}}));
  const AllowedCycles copy = marks;
  EXPECT_EQ(marks, copy);
}

TEST(AllowedCyclesTest, FilterHintsHidesMarkedCycleAndRetainsMark) {
  ravel::Graph g = MakeTriangleGraph();
  AllowedCycles marks;
  const AllowedCycles::CycleList initial = marks.FilterHints(g);
  ASSERT_EQ(initial.size(), 1U);

  marks.Add(initial.front());
  EXPECT_TRUE(marks.FilterHints(g).empty());
  // Пометка переживает повторный пересчёт на неизменном графе.
  EXPECT_TRUE(marks.FilterHints(g).empty());
  EXPECT_EQ(marks.Cycles().size(), 1U);
}

TEST(AllowedCyclesTest, FilterHintsForgetsMarkWhenCycleDisappears) {
  ravel::Graph g = MakeTriangleGraph();
  AllowedCycles marks;
  marks.Add(marks.FilterHints(g).front());
  ASSERT_TRUE(marks.FilterHints(g).empty());

  g.DeleteRelations({0});
  EXPECT_TRUE(marks.FilterHints(g).empty());
  EXPECT_TRUE(marks.Cycles().empty());

  // Как в текущем pull-контракте: если пересчёт успел выкинуть пометку,
  // undo ребра (RestoreRelations) подсказку не подавляет.
  g.RestoreRelations({0});
  EXPECT_EQ(marks.FilterHints(g).size(), 1U);
}

}  // namespace
