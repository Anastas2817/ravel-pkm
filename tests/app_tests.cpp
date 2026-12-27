#include "command.hpp"

#include <optional>
#include <utility>

#include <gtest/gtest.h>

namespace {

ravel::Graph MakeGraphWithTypes() {
  ravel::Graph g;
  g.AddNodeType("concept", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("is_a", "#112233", ravel::Arrow::solid, true, true);
  return g;
}

}  // namespace

TEST(AddNodeCmd, DoUndoRedo) {
  ravel::Graph g = MakeGraphWithTypes();
  ravel::app::CommandChronicle chronicle;

  ravel::app::AddNodeCmd cmd{.title = "Title", .type = "concept", .description = ""};
  ASSERT_TRUE(chronicle.Execute(cmd, g).has_value());
  ASSERT_TRUE(g.HasNode(0));

  ASSERT_TRUE(chronicle.Undo(g).has_value());
  EXPECT_FALSE(g.HasNode(0));

  // Redo restores the same entity (soft-delete), not a new one. NodeId 0
  // must not be mistaken for the command's "not executed yet" sentinel.
  ASSERT_TRUE(chronicle.Redo(g).has_value());
  ASSERT_TRUE(g.HasNode(0));
  EXPECT_EQ(g.GetNode(0).title, "Title");
}

TEST(AddRelationCmd, DoUndoRedo) {
  ravel::Graph g = MakeGraphWithTypes();
  const ravel::NodeId from = g.AddNode("A", "concept");
  const ravel::NodeId to = g.AddNode("B", "concept");
  ravel::app::CommandChronicle chronicle;

  ravel::app::AddRelationCmd cmd{.from = from, .to = to, .type = "is_a", .description = ""};
  ASSERT_TRUE(chronicle.Execute(cmd, g).has_value());
  ASSERT_TRUE(g.HasRelation(0));

  ASSERT_TRUE(chronicle.Undo(g).has_value());
  EXPECT_FALSE(g.HasRelation(0));

  // RelationId 0 is a real id, not the command's "not executed yet" sentinel.
  ASSERT_TRUE(chronicle.Redo(g).has_value());
  ASSERT_TRUE(g.HasRelation(0));
  EXPECT_EQ(g.GetRelation(0).from, from);
  EXPECT_EQ(g.GetRelation(0).to, to);
}

TEST(DeleteCmd, NodesOnlyCascadeUndoRedo) {
  ravel::Graph g = MakeGraphWithTypes();
  const ravel::NodeId a = g.AddNode("A", "concept");
  const ravel::NodeId b = g.AddNode("B", "concept");
  const ravel::NodeId c = g.AddNode("C", "concept");
  const ravel::RelationId ab = g.AddRelation(a, b, "is_a");
  const ravel::RelationId bc = g.AddRelation(b, c, "is_a");
  const ravel::Graph before = g;
  ravel::app::CommandChronicle chronicle;

  ravel::app::DeleteCmd cmd{{b}, {}, {}};
  ASSERT_TRUE(chronicle.Execute(cmd, g).has_value());
  EXPECT_FALSE(g.HasNode(b));
  EXPECT_FALSE(g.HasRelation(ab));  // cascade
  EXPECT_FALSE(g.HasRelation(bc));
  EXPECT_TRUE(g.HasNode(a));
  EXPECT_TRUE(g.HasNode(c));

  // Undo must resurrect the cascade too: deleted_relations captured it.
  ASSERT_TRUE(chronicle.Undo(g).has_value());
  EXPECT_TRUE(g.SessionEqual(before));

  ASSERT_TRUE(chronicle.Redo(g).has_value());
  EXPECT_FALSE(g.HasNode(b));
  EXPECT_FALSE(g.HasRelation(ab));
  EXPECT_FALSE(g.HasRelation(bc));
}

TEST(DeleteCmd, RelationsOnlyUndoRedo) {
  ravel::Graph g = MakeGraphWithTypes();
  const ravel::NodeId from = g.AddNode("A", "concept");
  const ravel::NodeId to = g.AddNode("B", "concept");
  const ravel::RelationId rid = g.AddRelation(from, to, "is_a");
  const ravel::Graph before = g;
  ravel::app::CommandChronicle chronicle;

  ravel::app::DeleteCmd cmd{{}, {rid}, {}};
  ASSERT_TRUE(chronicle.Execute(cmd, g).has_value());
  EXPECT_FALSE(g.HasRelation(rid));
  EXPECT_TRUE(g.HasNode(from));
  EXPECT_TRUE(g.HasNode(to));

  ASSERT_TRUE(chronicle.Undo(g).has_value());
  EXPECT_TRUE(g.SessionEqual(before));

  ASSERT_TRUE(chronicle.Redo(g).has_value());
  EXPECT_FALSE(g.HasRelation(rid));
}

TEST(DeleteCmd, DoUndoRedo) {
  ravel::Graph g = MakeGraphWithTypes();
  const ravel::NodeId a = g.AddNode("A", "concept");
  const ravel::NodeId b = g.AddNode("B", "concept");
  const ravel::NodeId c = g.AddNode("C", "concept");
  const ravel::NodeId d = g.AddNode("D", "concept");
  const ravel::RelationId ab = g.AddRelation(a, b, "is_a");
  const ravel::RelationId bc = g.AddRelation(b, c, "is_a");
  const ravel::RelationId cd = g.AddRelation(c, d, "is_a");
  const ravel::Graph before = g;
  ravel::app::CommandChronicle chronicle;

  // One gesture: node b (cascade takes ab and bc) + explicit edge cd.
  ravel::app::DeleteCmd cmd{{b}, {cd}, {}};
  ASSERT_TRUE(chronicle.Execute(cmd, g).has_value());
  EXPECT_FALSE(g.HasNode(b));
  EXPECT_FALSE(g.HasRelation(ab));  // cascade
  EXPECT_FALSE(g.HasRelation(bc));  // cascade
  EXPECT_FALSE(g.HasRelation(cd));  // explicit
  EXPECT_TRUE(g.HasNode(a));
  EXPECT_TRUE(g.HasNode(d));

  // Single undo restores the whole selection — nodes AND all dead relations.
  ASSERT_TRUE(chronicle.Undo(g).has_value());
  EXPECT_TRUE(g.SessionEqual(before));

  ASSERT_TRUE(chronicle.Redo(g).has_value());
  EXPECT_FALSE(g.HasNode(b));
  EXPECT_FALSE(g.HasRelation(ab));
  EXPECT_FALSE(g.HasRelation(bc));
  EXPECT_FALSE(g.HasRelation(cd));
}

TEST(DeleteCmd, ExplicitRelationIncidentToDeletedNodeIsNotDuplicated) {
  ravel::Graph g = MakeGraphWithTypes();
  const ravel::NodeId a = g.AddNode("A", "concept");
  const ravel::NodeId b = g.AddNode("B", "concept");
  const ravel::RelationId ab = g.AddRelation(a, b, "is_a");
  const ravel::Graph before = g;
  ravel::app::CommandChronicle chronicle;

  // The edge is listed explicitly AND absorbed by the node cascade: if
  // Delete named it twice, Undo would pass a duplicate id to
  // RestoreRelations. Execute stores its own copy, so the capture is checked
  // indirectly — a successful Undo + SessionEqual means the list was clean.
  ravel::app::DeleteCmd cmd{{a, b}, {ab}, {}};
  ASSERT_TRUE(chronicle.Execute(cmd, g).has_value());

  ASSERT_TRUE(chronicle.Undo(g).has_value());
  EXPECT_TRUE(g.SessionEqual(before));
}

TEST(MoveNodeCmd, DoUndoRedo) {
  ravel::Graph g = MakeGraphWithTypes();
  const ravel::NodeId a = g.AddNode("A", "concept", "", 1);
  g.MoveNode(a, ravel::Position{1.0, 2.0});
  ravel::app::CommandChronicle chronicle;

  ravel::app::MoveNodeCmd cmd{a, {0.0, 0.0}, {3.5, 4.5}};
  ASSERT_TRUE(chronicle.Execute(cmd, g).has_value());
  EXPECT_EQ(g.GetPosition(a), (ravel::Position{3.5, 4.5}));

  ASSERT_TRUE(chronicle.Undo(g).has_value());
  EXPECT_EQ(g.GetPosition(a), (ravel::Position{1.0, 2.0}));

  ASSERT_TRUE(chronicle.Redo(g).has_value());
  EXPECT_EQ(g.GetPosition(a), (ravel::Position{3.5, 4.5}));
}

TEST(MoveNodeCmdTest, DefaultPositionUndoRestoresOriginWithoutThrow) {
  // Регрессия: раньше MoveNodeCmd делал MoveNode(...).value() и падал с bad_optional_access
  // на узле с позицией по умолчанию.
  ravel::Graph g;
  g.AddNodeType("concept", "#112233", ravel::Shape::rect, "#445566");
  const ravel::NodeId id = g.AddNode("n", "concept");
  ravel::app::MoveNodeCmd cmd{id, {}, {5.0, 6.0}};
  ASSERT_TRUE(cmd.Do(g).has_value());
  EXPECT_EQ(g.GetPosition(id), (ravel::Position{5.0, 6.0}));
  ASSERT_TRUE(cmd.Undo(g).has_value());
  EXPECT_EQ(g.GetPosition(id), (ravel::Position{0.0, 0.0}));
}
