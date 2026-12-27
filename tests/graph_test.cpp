#ifdef _MSC_VER
#pragma warning(disable : 26495 26439)
#endif

#include "graph.hpp"

#include <limits>

#include <gtest/gtest.h>

using ravel::Graph;
using ravel::GraphSnapshot;
using ravel::Node;
using ravel::NodeId;
using ravel::NodeType;
using ravel::Relation;
using ravel::RelationId;
using ravel::RelationType;
using ravel::RelationTypeSnapshot;

TEST(GraphAddNode, CreatesZeroIdAndBumpsCounter) {
  Graph g;
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  const NodeId id = g.AddNode("Вещественная прямая", "model");
  EXPECT_THROW(g.AddNode("Сложение", "function"),
               ravel::DomainError);  // инвариант 5: тип есть в словаре
  EXPECT_EQ(id, 0);
  EXPECT_TRUE(g.HasNode(id));
  EXPECT_EQ(g.GetNode(id).type, "model");
  EXPECT_EQ(g.next_id_node(), id + 1);  // инвариант 1: счётчик выдал id

  EXPECT_THROW(g.AddNode("Математика", "model", "царица наук", -467.0), ravel::DomainError);
}

TEST(GraphAddNode, DirectSlotAndOutOfRangeReads) {
  Graph g;
  EXPECT_FALSE(g.HasNode(0));
  EXPECT_FALSE(g.HasNode(std::numeric_limits<NodeId>::max()));

  g.AddNodeType("model", "#000000", ravel::Shape::rect, "#000000");
  const NodeId id = g.AddNode("Первый", "model");
  const ravel::Position pos{10.0, 20.0};
  g.MoveNode(id, pos);

  EXPECT_EQ(g.GetNode(0).title, "Первый");
  EXPECT_EQ(g.GetPosition(0), std::optional<ravel::Position>(pos));
  EXPECT_FALSE(g.HasNode(1));
  EXPECT_FALSE(g.HasNode(std::numeric_limits<NodeId>::max()));
}

TEST(GraphSparseAccess, IsolatedNodeQueriesReturnEmpty) {
  Graph g;
  g.AddNodeType("model", "#000000", ravel::Shape::rect, "#000000");
  g.AddRelationType("is_a", "#000000", ravel::Arrow::solid, false, true);
  const NodeId from = g.AddNode("A", "model");
  const NodeId to = g.AddNode("B", "model");

  EXPECT_EQ(g.ResolveRelationId(from, to, "is_a"), std::nullopt);

  g.DeleteNodes({from});
  g.RestoreNodes({from});
  EXPECT_TRUE(g.HasNode(from));
}

TEST(GraphAddRelation, CreatesZeroIdAccessEntryAndBumpsCounter) {
  Graph g;
  g.AddRelationType("has_special_case", "#3ba895", ravel::Arrow::solid, false, true);
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  NodeId from = g.AddNode("Признак Дирихле", "model");
  NodeId to = g.AddNode("Признак Лейбница", "model");
  const RelationId id = g.AddRelation(from, to, "has_special_case");

  EXPECT_THROW(g.AddRelation(from, 3, "has_special_case"),
               ravel::DomainError);  // инвариант 4: from и to существуют
  EXPECT_THROW(g.AddRelation(5, to, "has_special_case"),
               ravel::DomainError);  // инвариант 4: from и to существуют
  EXPECT_THROW(g.AddRelation(from, to, "is_a"),
               ravel::DomainError);  // инвариант  5: тип есть в словаре

  EXPECT_EQ(id, 0);
  EXPECT_TRUE(g.HasRelation(id));
  EXPECT_FALSE(g.HasRelation(std::numeric_limits<RelationId>::max()));
  EXPECT_EQ(g.ResolveRelationId(from, to, "has_special_case"), id);
  EXPECT_EQ(g.next_id_relation(), id + 1);  // инвариант 1: счётчик выдал id
}

TEST(GraphHasRelation, NegativeRelation) {
  Graph g;
  g.AddNodeType("model", "#000000", ravel::Shape::rect, "#000000");
  g.AddRelationType("isomorphic_to", "#000000", ravel::Arrow::solid, true, true);
  EXPECT_FALSE(g.HasRelation(0));
  NodeId from = g.AddNode("ряд", "model");
  NodeId to = g.AddNode("последовательность", "model");
  RelationId cur = g.AddRelation(from, to, "isomorphic_to");
  EXPECT_TRUE(g.HasRelation(cur));
  EXPECT_FALSE(g.HasRelation(999));
  EXPECT_TRUE(g.HasNode(0));
  EXPECT_FALSE(g.HasNode(999));
}

TEST(GraphDeleteNodes, DeleteAccess) {
  Graph g;
  g.AddRelationType("has_special_case", "#000000", ravel::Arrow::solid, false, true);
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  NodeId from = g.AddNode("Признак Дирихле", "model");
  NodeId to1 = g.AddNode("Признак Лейбница", "model");
  NodeId to2 = g.AddNode("Признак Абеля", "model");
  const RelationId id1 = g.AddRelation(from, to1, "has_special_case");
  const RelationId id2 = g.AddRelation(from, to2, "has_special_case");
  g.DeleteNodes({from});
  EXPECT_FALSE(g.HasNode(from));
  EXPECT_FALSE(g.HasRelation(id1));
  EXPECT_FALSE(g.HasRelation(id2));
  EXPECT_THROW((void)g.GetRelation(id1), ravel::DomainError);  // (void): [[nodiscard]] + -Werror
  EXPECT_THROW((void)g.GetRelation(id2), ravel::DomainError);  // (void): [[nodiscard]] + -Werror
  EXPECT_TRUE(g.HasNode(to1) && g.HasNode(to2));
  EXPECT_EQ(g.next_id_node(), to2 + 1);  // инвариант 1: id не переиспользуются
}

TEST(GraphMoveNode, SetNewHandPosition) {
  Graph g;
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  NodeId id = g.AddNode("Датчик Холла", "model", "лаба по физике", 1);
  g.MoveNode(id, {100.0, 100.0});
  std::optional<ravel::Position> before = g.GetPosition(id);
  EXPECT_EQ(before.value(), ravel::Position(100.0, 100.0));
  std::optional<ravel::Position> prev = g.MoveNode(id, {-100, -100});
  EXPECT_EQ(prev.value(), ravel::Position(100.0, 100.0));
  EXPECT_TRUE(g.HasNode(id));
  ravel::Position res{-100.0, -100.0};
  EXPECT_EQ(g.GetPosition(id).value(), res);

  NodeId temp = g.AddNode("Коаксильный кабель", "model");
  g.DeleteNodes({temp});
  EXPECT_THROW(g.MoveNode(temp, {-100, 100}), ravel::DomainError);

  NodeId primitive = g.AddNode("Магнитное поле", "model");
  std::optional<ravel::Position> simple = g.MoveNode(primitive, {30.0, 20.0});
  EXPECT_EQ(simple, std::nullopt);
}

TEST(GraphFromSnapshot, ValidGraphWithCorrectInvariantsAndHoles) {
  GraphSnapshot src;
  src.next_id_node = 9;
  src.next_id_relation = 5;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 2;
  const NodeId kAliveNode3 = 5;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "model");
  src.positions.push_back(std::nullopt);
  const double size = 4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  const ravel::Position pos{4.0, 8.0};
  src.positions.push_back(pos);
  src.nodes.emplace_back(kAliveNode3, "Телескопический ряд", "model");
  src.positions.push_back(pos);
  const RelationId kAliveRelation = 3;
  src.relations.emplace_back(kAliveRelation, kAliveNode1, kAliveNode2, "has_special_case");

  Graph g = Graph::FromSnapshot(src);
  EXPECT_EQ(g.next_id_node(), src.next_id_node);
  EXPECT_EQ(g.next_id_relation(), src.next_id_relation);

  std::map<std::string, NodeType> right_node_types;
  right_node_types.emplace("model", NodeType("#000000", ravel::Shape::rect, "#000000"));
  EXPECT_EQ(g.ontology_node(), right_node_types);

  std::map<std::string, RelationType> right_relation_types;
  right_relation_types.emplace("has_special_case",
                               RelationType("#000000", ravel::Arrow::solid, false, true));
  EXPECT_EQ(g.ontology_relation(), right_relation_types);

  for (NodeId id = 0; id < src.next_id_node; ++id) {
    if (id == kAliveNode1 || id == kAliveNode2 || id == kAliveNode3) {
      EXPECT_TRUE(g.HasNode(id));
    } else {
      EXPECT_FALSE(g.HasNode(id));
    }
  }
  EXPECT_EQ(g.GetNode(kAliveNode1).id, kAliveNode1);
  EXPECT_EQ(g.GetNode(kAliveNode1).title, "Ряд Дирихле");
  EXPECT_EQ(g.GetNode(kAliveNode1).type, "model");
  EXPECT_EQ(g.GetNode(kAliveNode2).id, kAliveNode2);
  EXPECT_EQ(g.GetNode(kAliveNode2).title, "Гармонический ряд");
  EXPECT_EQ(g.GetNode(kAliveNode2).type, "model");
  EXPECT_EQ(g.GetNode(kAliveNode2).description, "1/n");
  EXPECT_EQ(g.GetNode(kAliveNode2).size, size);
  EXPECT_EQ(g.GetPosition(kAliveNode2).value(), pos);
  EXPECT_EQ(g.GetNode(kAliveNode3).id, kAliveNode3);
  EXPECT_EQ(g.GetNode(kAliveNode3).title, "Телескопический ряд");
  EXPECT_EQ(g.GetNode(kAliveNode3).type, "model");

  for (RelationId id = 0; id < src.next_id_relation; ++id) {
    if (id == kAliveRelation) {
      EXPECT_TRUE(g.HasRelation(id));
    } else {
      EXPECT_FALSE(g.HasRelation(id));
    }
  }
  EXPECT_EQ(g.GetRelation(kAliveRelation).from, kAliveNode1);
  EXPECT_EQ(g.GetRelation(kAliveRelation).to, kAliveNode2);
  EXPECT_EQ(g.GetRelation(kAliveRelation).description, "");
  EXPECT_EQ(g.GetRelation(kAliveRelation).type, "has_special_case");
}

TEST(GraphFromSnapshot, EmptySnapshot) {
  GraphSnapshot src;
  Graph g = Graph::FromSnapshot(src);
  EXPECT_EQ(g.next_id_node(), 0);
  EXPECT_EQ(g.next_id_relation(), 0);
  const std::map<std::string, NodeType> empty_node_type;
  EXPECT_EQ(g.ontology_node(), empty_node_type);
  const std::map<std::string, RelationType> empty_relation_type;
  EXPECT_EQ(g.ontology_relation(), empty_relation_type);
  EXPECT_FALSE(g.HasNode(0));
  EXPECT_FALSE(g.HasNode(1));
  EXPECT_FALSE(g.HasRelation(0));
}

TEST(GraphFromSnapshot, NodeZeroRoundTrip) {
  GraphSnapshot src;
  src.next_id_node = 1;
  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.nodes.emplace_back(0, "Нулевой", "model");
  const ravel::Position pos{3.0, 4.0};
  src.positions.push_back(pos);

  Graph g = Graph::FromSnapshot(src);
  ASSERT_TRUE(g.HasNode(0));
  EXPECT_EQ(g.GetNode(0).title, "Нулевой");
  EXPECT_EQ(g.GetPosition(0), std::optional<ravel::Position>(pos));

  const GraphSnapshot dest = g.ToSnapshot();
  EXPECT_EQ(dest.next_id_node, 1);
  EXPECT_EQ(dest.nodes, src.nodes);
  EXPECT_EQ(dest.positions, src.positions);
  EXPECT_TRUE(g.SessionEqual(Graph::FromSnapshot(dest)));
}

TEST(GraphFromSnapshot, RelationZeroRoundTrip) {
  GraphSnapshot src;
  src.next_id_node = 1;
  src.next_id_relation = 2;
  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("is_a", RelationTypeSnapshot("#000000", "solid", false, true));
  src.nodes.emplace_back(0, "Нулевой", "model");
  src.positions.push_back(std::nullopt);
  src.relations.emplace_back(0, 0, 0, "is_a");

  Graph g = Graph::FromSnapshot(src);
  ASSERT_TRUE(g.HasRelation(0));
  EXPECT_EQ(g.GetRelation(0).from, 0);
  EXPECT_EQ(g.GetRelation(0).to, 0);

  std::vector<RelationId> live_ids;
  g.ForEachLiveRelation([&live_ids](const Relation& relation) {
    live_ids.push_back(relation.id);
    return true;
  });
  EXPECT_EQ(live_ids, std::vector<RelationId>{0});

  const GraphSnapshot dest = g.ToSnapshot();
  EXPECT_EQ(dest.next_id_relation, 2);
  EXPECT_EQ(dest.relations, src.relations);
  EXPECT_TRUE(g.SessionEqual(Graph::FromSnapshot(dest)));
}

TEST(GraphFromSnapshot, TypesOnlyEmptySnapshotRoundTrip) {
  GraphSnapshot src;
  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("is_a", RelationTypeSnapshot("#000000", "solid", false, true));

  const GraphSnapshot dest = Graph::FromSnapshot(src).ToSnapshot();
  EXPECT_EQ(dest.next_id_node, 0);
  EXPECT_EQ(dest.next_id_relation, 0);
  EXPECT_EQ(dest.ontology_node, src.ontology_node);
  EXPECT_EQ(dest.ontology_relation, src.ontology_relation);
  EXPECT_TRUE(dest.nodes.empty());
  EXPECT_TRUE(dest.relations.empty());
}

TEST(GraphFromSnapshot, HistoricalDeadSlotCannotBeRestored) {
  GraphSnapshot src;
  src.next_id_node = 1;
  Graph g = Graph::FromSnapshot(src);

  ASSERT_FALSE(g.HasNode(0));
  EXPECT_THROW(g.RestoreNodes({0}), ravel::DomainError);
}

TEST(GraphFromSnapshot, HistoricalDeadRelationSlotCannotBeRestored) {
  GraphSnapshot src;
  src.next_id_node = 1;
  src.next_id_relation = 1;
  Graph g = Graph::FromSnapshot(src);

  ASSERT_FALSE(g.HasRelation(0));
  EXPECT_THROW(g.RestoreRelations({0}), ravel::DomainError);
}

TEST(GraphFromSnapshot, NextLessThanMaxId) {
  GraphSnapshot src;
  src.next_id_node = 9;
  src.next_id_relation = 5;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 2;
  const NodeId kAliveNode3 = 11;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "model");
  src.positions.push_back(std::nullopt);
  const double size = 4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  const ravel::Position hand_position = {4.0, 8.0};
  src.positions.push_back(hand_position);
  src.nodes.emplace_back(kAliveNode3, "Телескопический ряд", "model");
  src.positions.push_back(std::nullopt);
  const RelationId kAliveRelation = 3;
  src.relations.emplace_back(kAliveRelation, kAliveNode1, kAliveNode2, "has_special_case");

  EXPECT_THROW(Graph::FromSnapshot(src), std::runtime_error);
}

TEST(GraphFromSnapshot, NonPositiveNodeSize) {
  // Node — DTO без собственных инвариантов; граница FromSnapshot обязана
  // отклонить некорректный размер до построения Graph.
  GraphSnapshot src;
  src.next_id_node = 9;
  src.next_id_relation = 5;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 2;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "model");
  src.positions.push_back(std::nullopt);
  const double size = -4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  src.positions.push_back(std::nullopt);

  EXPECT_THROW(Graph::FromSnapshot(src), std::runtime_error);
}

TEST(GraphFromSnapshot, InvalidNodeType) {
  GraphSnapshot src;
  src.next_id_node = 9;
  src.next_id_relation = 5;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 2;
  const NodeId kAliveNode3 = 5;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "mod");
  src.positions.push_back(std::nullopt);
  const double size = 4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  const ravel::Position hand_position{4.0, 8.0};
  src.positions.push_back(hand_position);
  src.nodes.emplace_back(kAliveNode3, "Телескопический ряд", "model");
  src.positions.push_back(std::nullopt);
  const RelationId kAliveRelation = 3;
  src.relations.emplace_back(kAliveRelation, kAliveNode1, kAliveNode2, "has_special_case");

  EXPECT_THROW(Graph::FromSnapshot(src), std::runtime_error);
}

TEST(GraphFromSnapshot, InvalidRelationType) {
  GraphSnapshot src;
  src.next_id_node = 9;
  src.next_id_relation = 5;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 2;
  const NodeId kAliveNode3 = 5;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "model");
  src.positions.push_back(std::nullopt);
  const double size = 4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  const ravel::Position hand_position{4.0, 8.0};
  src.positions.push_back(hand_position);
  src.nodes.emplace_back(kAliveNode3, "Телескопический ряд", "model");
  src.positions.push_back(std::nullopt);
  const RelationId kAliveRelation = 3;
  src.relations.emplace_back(kAliveRelation, kAliveNode1, kAliveNode2, "has_ecial_case");

  EXPECT_THROW(Graph::FromSnapshot(src), std::runtime_error);
}

TEST(GraphFromSnapshot, RelationToNonExistentTo) {
  GraphSnapshot src;
  src.next_id_node = 9;
  src.next_id_relation = 5;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 2;
  const NodeId kAliveNode3 = 5;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "model");
  src.positions.push_back(std::nullopt);
  const double size = 4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  src.positions.push_back(std::nullopt);
  src.nodes.emplace_back(kAliveNode3, "Телескопический ряд", "model");
  src.positions.push_back(std::nullopt);
  const RelationId kAliveRelation = 3;
  const NodeId kDead = 56;
  src.relations.emplace_back(kAliveRelation, kAliveNode1, kDead, "has_special_case");

  EXPECT_THROW(Graph::FromSnapshot(src), std::runtime_error);
}

TEST(GraphFromSnapshot, RelationToNonExistentFrom) {
  GraphSnapshot src;
  src.next_id_node = 9;
  src.next_id_relation = 5;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 2;
  const NodeId kAliveNode3 = 5;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "model");
  src.positions.push_back(std::nullopt);
  const double size = 4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  src.positions.push_back(std::nullopt);
  src.nodes.emplace_back(kAliveNode3, "Телескопический ряд", "model");
  src.positions.push_back(std::nullopt);
  const RelationId kAliveRelation = 3;
  const NodeId kDead = 56;

  src.relations.emplace_back(kAliveRelation, kDead, kAliveNode2, "has_special_case");

  EXPECT_THROW(Graph::FromSnapshot(src), std::runtime_error);
}

TEST(GraphFromSnapshot, NextIdNodeTooBig) {
  GraphSnapshot src;
  src.next_id_node = 100000000000000000;
  src.next_id_relation = 5;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 2;
  const NodeId kAliveNode3 = 5;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "model");
  src.positions.push_back(std::nullopt);
  const double size = 4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  src.positions.push_back(std::nullopt);
  src.nodes.emplace_back(kAliveNode3, "Телескопический ряд", "model");
  src.positions.push_back(std::nullopt);
  const RelationId kAliveRelation = 3;
  src.relations.emplace_back(kAliveRelation, kAliveNode1, kAliveNode2, "has_special_case");

  EXPECT_THROW(Graph::FromSnapshot(src), std::runtime_error);
}

TEST(GraphFromSnapshot, RepeatedIdNode) {
  GraphSnapshot src;
  src.next_id_node = 100;
  src.next_id_relation = 5;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 5;
  const NodeId kAliveNode3 = 5;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "model");
  src.positions.push_back(std::nullopt);
  const double size = 4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  src.positions.push_back(std::nullopt);
  src.nodes.emplace_back(kAliveNode3, "Телескопический ряд", "model");
  src.positions.push_back(std::nullopt);
  const RelationId kAliveRelation = 3;
  src.relations.emplace_back(kAliveRelation, kAliveNode1, kAliveNode2, "has_special_case");

  EXPECT_THROW(Graph::FromSnapshot(src), std::runtime_error);
}

TEST(GraphFromSnapshot, RepeatedIdRelation) {
  GraphSnapshot src;
  src.next_id_node = 100;
  src.next_id_relation = 5;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 2;
  const NodeId kAliveNode3 = 5;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "model");
  src.positions.push_back(std::nullopt);
  const double size = 4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  src.positions.push_back(std::nullopt);
  src.nodes.emplace_back(kAliveNode3, "Телескопический ряд", "model");
  src.positions.push_back(std::nullopt);
  const RelationId kAliveRelation = 3;
  src.relations.emplace_back(kAliveRelation, kAliveNode1, kAliveNode2, "has_special_case");
  src.relations.emplace_back(kAliveRelation, kAliveNode1, kAliveNode3, "has_special_case");

  EXPECT_THROW(Graph::FromSnapshot(src), std::runtime_error);
}

TEST(GraphForEachLive, TryIterate) {
  Graph src;
  src.AddRelationType("has_special_case", "#000000", ravel::Arrow::solid, false, true);
  src.AddRelationType("boils_down_to", "#3ba895", ravel::Arrow::solid, false, true);
  src.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  NodeId node1 = src.AddNode("Числовой ряд", "model");
  NodeId node2 = src.AddNode("Функциональный ряд", "model");
  [[maybe_unused]] NodeId node3 = src.AddNode("Ряд", "model");
  src.AddRelation(node3, node1, "has_special_case");
  src.AddRelation(node3, node2, "has_special_case");
  [[maybe_unused]] RelationId relation3 = src.AddRelation(node2, node1, "boils_down_to");
  NodeId node4 = src.AddNode("Признак Дирихле", "model");
  NodeId deleted5 = src.AddNode("Признак Лейбница", "model");
  NodeId node6 = src.AddNode("Признак Абеля", "model");
  [[maybe_unused]] RelationId relation4 = src.AddRelation(node1, node4, "has_special_case");
  [[maybe_unused]] RelationId deleted_rel5 = src.AddRelation(node4, deleted5, "has_special_case");
  [[maybe_unused]] RelationId relation6 = src.AddRelation(node4, node6, "has_special_case");
  NodeId deleted7 = src.AddNode("Признак Вейерштрасса", "model");
  NodeId deleted8 = src.AddNode("Признак Коши", "model");
  [[maybe_unused]] RelationId deleted_rel7 = src.AddRelation(node2, deleted7, "has_special_case");
  [[maybe_unused]] RelationId deleted_rel8 = src.AddRelation(node2, deleted8, "has_special_case");
  src.DeleteNodes({deleted5, deleted7, deleted8});

  std::vector<NodeId> live_node_ids;
  std::vector<RelationId> live_relation_ids;
  src.ForEachLiveNode([&live_node_ids](const Node& node) {
    live_node_ids.push_back(node.id);
    return true;
  });
  src.ForEachLiveRelation([&live_relation_ids](const Relation& relation) {
    live_relation_ids.push_back(relation.id);
    return true;
  });

  std::vector<NodeId> expected_live_node_id({0, 1, 2, 3, 5});
  std::vector<RelationId> expected_live_relation_id({0, 1, 2, 3, 5});
  EXPECT_EQ(live_node_ids, expected_live_node_id);
  EXPECT_EQ(live_relation_ids, expected_live_relation_id);

  const NodeId search_for_id = 3;
  Node search_for(0, "", "");
  src.ForEachLiveNode([&search_for_id, &search_for](const Node& node) {
    if (search_for_id == node.id) {
      search_for = node;
      return false;
    } else {
      return true;
    }
  });
  EXPECT_EQ(search_for.id, search_for_id);
  EXPECT_EQ(search_for.title, "Признак Дирихле");
  EXPECT_EQ(search_for.type, "model");

  const RelationId search_for_id_r = 3;
  Relation search_for_r(0, 0, 0, "");
  src.ForEachLiveRelation([&search_for_id_r, &search_for_r](const Relation& relation) {
    if (search_for_id_r == relation.id) {
      search_for_r = relation;
      return false;
    } else {
      return true;
    }
  });
  EXPECT_EQ(search_for_r.id, search_for_id_r);
  EXPECT_EQ(search_for_r.from, 0);
  EXPECT_EQ(search_for_r.to, 3);
  EXPECT_EQ(search_for_r.type, "has_special_case");
}

TEST(GraphToSnapshot, ValidGraphSnapshotWithHoles) {
  Graph src;
  src.AddRelationType("has_special_case", "#000000", ravel::Arrow::solid, false, true);
  src.AddRelationType("boils_down_to", "#3ba895", ravel::Arrow::solid, false, true);
  src.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  NodeId node1 = src.AddNode("Числовой ряд", "model");
  NodeId node2 = src.AddNode("Функциональный ряд", "model");
  NodeId node3 = src.AddNode("Ряд", "model");
  src.AddRelation(node3, node1, "has_special_case");
  src.AddRelation(node3, node2, "has_special_case");
  RelationId relation3 = src.AddRelation(node2, node1, "boils_down_to");
  NodeId node4 = src.AddNode("Признак Дирихле", "model");
  NodeId deleted5 = src.AddNode("Признак Лейбница", "model");
  NodeId node6 = src.AddNode("Признак Абеля", "model");
  RelationId relation4 = src.AddRelation(node1, node4, "has_special_case");
  [[maybe_unused]] RelationId deleted_rel5 = src.AddRelation(node4, deleted5, "has_special_case");
  RelationId relation6 = src.AddRelation(node4, node6, "has_special_case");
  NodeId deleted7 = src.AddNode("Признак Вейерштрасса", "model");
  NodeId deleted8 = src.AddNode("Признак Коши", "model");
  [[maybe_unused]] RelationId deleted_rel7 = src.AddRelation(node2, deleted7, "has_special_case");
  [[maybe_unused]] RelationId deleted_rel8 = src.AddRelation(node2, deleted8, "has_special_case");
  src.DeleteNodes({deleted5, deleted7, deleted8});

  NodeId right_next_id_node = src.next_id_node();
  NodeId right_next_id_relation = src.next_id_relation();
  ravel::NodeTypeSnapshots right_ontology_node{{"model", {"#4a90d9", "rect", "#000000"}}};
  ravel::RelationTypeSnapshots right_ontology_relation{
      {"boils_down_to", {"#3ba895", "solid", false, true}},
      {"has_special_case", {"#000000", "solid", false, true}}};
  std::vector<Node> right_nodes;
  std::vector<std::optional<ravel::Position>> right_positions;
  right_nodes.emplace_back(node1, "Числовой ряд", "model");
  right_positions.push_back(std::nullopt);
  right_nodes.emplace_back(node2, "Функциональный ряд", "model");
  right_positions.push_back(std::nullopt);
  right_nodes.emplace_back(node3, "Ряд", "model");
  right_positions.push_back(std::nullopt);
  right_nodes.emplace_back(node4, "Признак Дирихле", "model");
  right_positions.push_back(std::nullopt);
  right_nodes.emplace_back(node6, "Признак Абеля", "model");
  right_positions.push_back(std::nullopt);
  std::vector<Relation> right_relations;
  right_relations.emplace_back(0, node3, node1, "has_special_case");
  right_relations.emplace_back(1, node3, node2, "has_special_case");
  right_relations.emplace_back(relation3, node2, node1, "boils_down_to");
  right_relations.emplace_back(relation4, node1, node4, "has_special_case");
  right_relations.emplace_back(relation6, node4, node6, "has_special_case");

  GraphSnapshot dest = src.ToSnapshot();
  EXPECT_EQ(dest.next_id_node, right_next_id_node);
  EXPECT_EQ(dest.next_id_relation, right_next_id_relation);

  EXPECT_EQ(dest.ontology_node, right_ontology_node);
  EXPECT_EQ(dest.ontology_relation, right_ontology_relation);

  EXPECT_EQ(dest.nodes, right_nodes);
  EXPECT_EQ(dest.relations, right_relations);

  EXPECT_EQ(dest.positions, right_positions);
}

TEST(GraphDeleteRelations, DuplicateRelationIdsInArgument) {
  // Контракт идемпотентности (implementation.md): дубликат id в списке на удаление —
  // вырожденный случай корректного запроса, не ошибка.
  Graph g;
  g.AddRelationType("has_special_case", "#000000", ravel::Arrow::solid, false, true);
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  NodeId from = g.AddNode("Числовой ряд", "model");
  NodeId to = g.AddNode("Функциональный ряд", "model");
  const RelationId id1 = g.AddRelation(from, to, "has_special_case");
  const RelationId id2 = g.AddRelation(to, from, "has_special_case");

  g.DeleteRelations({id1, id1, id2});  // не бросает, состояние корректно

  EXPECT_FALSE(g.HasRelation(id1));
  EXPECT_FALSE(g.HasRelation(id2));
  EXPECT_TRUE(g.HasNode(from) && g.HasNode(to));  // узлы не пострадали

  NodeId big = g.AddNode("Ряд", "model");
  const RelationId deleted = g.AddRelation(big, to, "has_special_case");

  g.DeleteRelations({deleted});
  EXPECT_THROW(g.DeleteRelations({deleted}), ravel::DomainError);
}

TEST(GraphDeleteNodes, DuplicateNodeIdsInArgument) {
  // Тот же контракт идемпотентности для DeleteNodes: повтор id удаляет один раз.
  Graph g;
  g.AddRelationType("has_special_case", "#000000", ravel::Arrow::solid, false, true);
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  NodeId from = g.AddNode("Числовой ряд", "model");
  NodeId to = g.AddNode("Функциональный ряд", "model");
  NodeId big = g.AddNode("Ряд", "model");
  const RelationId id = g.AddRelation(from, to, "has_special_case");

  g.DeleteNodes({from, from});  // не бросает

  EXPECT_FALSE(g.HasNode(from));
  EXPECT_TRUE(g.HasNode(to));
  EXPECT_FALSE(g.HasRelation(id));

  g.DeleteNodes({big});
  EXPECT_THROW(g.DeleteNodes({big}), ravel::DomainError);
}

TEST(GraphDelete, MixedSelectionOneGesture) {
  // Выделение целиком (узлы + рёбра) — один вызов, одна запись для undo.
  // Ребро, перечисленное явно и инцидентное удаляемому узлу, поглощается
  // каскадом: бросок исключения здесь недопустим.
  Graph g;
  g.AddRelationType("has_special_case", "#000000", ravel::Arrow::solid, false, true);
  g.AddRelationType("generalizes", "#3ba895", ravel::Arrow::solid, false, true);
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  const NodeId a = g.AddNode("Числовой ряд", "model");
  const NodeId b = g.AddNode("Функциональный ряд", "model");
  const NodeId c = g.AddNode("Степенной ряд", "model");
  const RelationId cascade = g.AddRelation(a, b, "has_special_case");
  const RelationId untouched = g.AddRelation(b, c, "has_special_case");
  const RelationId standalone = g.AddRelation(a, c, "generalizes");

  const std::set<RelationId> deleted = g.Delete({a}, {cascade, standalone});

  EXPECT_FALSE(g.HasNode(a));
  EXPECT_TRUE(g.HasNode(b) && g.HasNode(c));
  EXPECT_FALSE(g.HasRelation(cascade));
  EXPECT_FALSE(g.HasRelation(standalone));
  EXPECT_TRUE(g.HasRelation(untouched));  // не входило в выделение
  // Возврат — объединение явных и каскадных id, ровно что нужно Undo.
  EXPECT_EQ(std::set<RelationId>(deleted.begin(), deleted.end()),
            (std::set<RelationId>{cascade, standalone}));
}

TEST(GraphDelete, ReturnedIdsDriveFullUndo) {
  // Контракт с DeleteCmd::Undo: возвращённое множество id + RestoreNodes
  // восстанавливают выделение целиком за один шаг.
  Graph g;
  g.AddRelationType("has_special_case", "#000000", ravel::Arrow::solid, false, true);
  g.AddRelationType("generalizes", "#3ba895", ravel::Arrow::solid, false, true);
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  const NodeId a = g.AddNode("Числовой ряд", "model");
  const NodeId b = g.AddNode("Функциональный ряд", "model");
  const NodeId c = g.AddNode("Степенной ряд", "model");
  const RelationId cascade = g.AddRelation(a, b, "has_special_case");
  const RelationId untouched = g.AddRelation(b, c, "has_special_case");
  const RelationId standalone = g.AddRelation(a, c, "generalizes");

  const std::set<RelationId> deleted = g.Delete({a}, {cascade, standalone});
  g.RestoreNodes({a});
  g.RestoreRelations(deleted);

  EXPECT_TRUE(g.HasNode(a));
  EXPECT_TRUE(g.HasRelation(cascade));
  EXPECT_TRUE(g.HasRelation(standalone));
  EXPECT_TRUE(g.HasRelation(untouched));
  EXPECT_EQ(g.ResolveRelationId(a, b, "has_special_case"), cascade);
  EXPECT_EQ(g.ResolveRelationId(b, c, "has_special_case"), untouched);
}

TEST(GraphDelete, DelegatesMatchSingleEntryPoint) {
  // DeleteNodes/DeleteRelations — именованные делегаты к Delete, не копии:
  // результат обязан совпадать с прямым вызовом Delete (сверка всей сессии).
  auto build = [](Graph& g, NodeId& a, NodeId& b, RelationId& r) {
    g.AddRelationType("has_special_case", "#000000", ravel::Arrow::solid, false, true);
    g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
    a = g.AddNode("Числовой ряд", "model");
    b = g.AddNode("Функциональный ряд", "model");
    r = g.AddRelation(a, b, "has_special_case");
  };

  Graph via_delegate;
  NodeId a1 = 0;
  NodeId b1 = 0;
  RelationId r1 = 0;
  build(via_delegate, a1, b1, r1);
  via_delegate.DeleteNodes({a1});

  Graph via_single;
  NodeId a2 = 0;
  NodeId b2 = 0;
  RelationId r2 = 0;
  build(via_single, a2, b2, r2);
  via_single.Delete({a2}, {});

  EXPECT_TRUE(via_delegate.SessionEqual(via_single));

  Graph rel_delegate;
  NodeId a3 = 0;
  NodeId b3 = 0;
  RelationId r3 = 0;
  build(rel_delegate, a3, b3, r3);
  rel_delegate.DeleteRelations({r3});

  Graph rel_single;
  NodeId a4 = 0;
  NodeId b4 = 0;
  RelationId r4 = 0;
  build(rel_single, a4, b4, r4);
  rel_single.Delete({}, {r4});

  EXPECT_TRUE(rel_delegate.SessionEqual(rel_single));
}

TEST(GraphDelete, DeadIdThrows) {
  // Граница контракта прежняя: id, мёртвый до вызова, — ошибка.
  Graph g;
  g.AddRelationType("has_special_case", "#000000", ravel::Arrow::solid, false, true);
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  const NodeId a = g.AddNode("Числовой ряд", "model");
  const NodeId b = g.AddNode("Функциональный ряд", "model");
  const RelationId r = g.AddRelation(a, b, "has_special_case");

  g.Delete({a}, {r});
  EXPECT_THROW((void)g.Delete({a}, {}), ravel::DomainError);
  EXPECT_THROW((void)g.Delete({}, {r}), ravel::DomainError);
}

TEST(GraphFromSnapshot, IdBeyondNextIdUnsorted) {
  // Правило 22: вход полный и валидный ровно в одном месте — узел id 7 при
  // next_id_node = 4. Порядок [1, 7, 3]: старая проверка через back() (id 3 < 4)
  // пропускала этот файл и доходила до записи за пределами вектора (UB).
  GraphSnapshot src;
  src.next_id_node = 4;
  src.next_id_relation = 2;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  src.nodes.emplace_back(1, "Ряд Дирихле", "model");
  src.positions.push_back(std::nullopt);
  src.nodes.emplace_back(7, "Гармонический ряд", "model");
  src.positions.push_back(std::nullopt);
  src.nodes.emplace_back(3, "Телескопический ряд", "model");
  src.positions.push_back(std::nullopt);
  src.relations.emplace_back(1, 1, 3, "has_special_case");

  EXPECT_THROW(Graph::FromSnapshot(src), std::runtime_error);
}

TEST(GraphFromSnapshot, UnsortedOrderAccepted) {
  // Порядок id в снимке не контракт (R11, ToSnapshot пишет в порядке access_):
  // несортированный, но валидный снимок обязан грузиться.
  GraphSnapshot src;
  src.next_id_node = 4;
  src.next_id_relation = 2;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  src.nodes.emplace_back(3, "Телескопический ряд", "model");
  src.positions.push_back(std::nullopt);
  src.nodes.emplace_back(1, "Ряд Дирихле", "model");
  src.positions.push_back(std::nullopt);
  src.nodes.emplace_back(2, "Гармонический ряд", "model");
  ravel::Position pos{4.0, 8.0};
  src.positions.push_back(pos);
  src.relations.emplace_back(1, 1, 2, "has_special_case");

  Graph g = Graph::FromSnapshot(src);
  EXPECT_TRUE(g.HasNode(1) && g.HasNode(2) && g.HasNode(3));
  EXPECT_EQ(g.GetNode(1).title, "Ряд Дирихле");
  EXPECT_EQ(g.GetNode(3).title, "Телескопический ряд");
  EXPECT_TRUE(g.HasRelation(1));
  EXPECT_EQ(g.next_id_node(), 4);
  EXPECT_EQ(g.GetPosition(2).value(), pos);
}

TEST(GraphRestoreNodes, ToResurrectNodes) {
  Graph src;
  src.AddRelationType("has_special_case", "#000000", ravel::Arrow::solid, false, true);
  src.AddRelationType("boils_down_to", "#3ba895", ravel::Arrow::solid, false, true);
  src.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  NodeId node1 = src.AddNode("Числовой ряд", "model");
  NodeId node2 = src.AddNode("Функциональный ряд", "model");
  [[maybe_unused]] NodeId node3 = src.AddNode("Ряд", "model");
  src.AddRelation(node3, node1, "has_special_case");
  src.AddRelation(node3, node2, "has_special_case");
  [[maybe_unused]] RelationId relation3 = src.AddRelation(node2, node1, "boils_down_to");
  NodeId node4 = src.AddNode("Признак Дирихле", "model");
  NodeId deleted5 = src.AddNode("Признак Лейбница", "model");
  NodeId node6 = src.AddNode("Признак Абеля", "model");
  [[maybe_unused]] RelationId relation4 = src.AddRelation(node1, node4, "has_special_case");
  RelationId deleted_rel5 = src.AddRelation(node4, deleted5, "has_special_case");
  [[maybe_unused]] RelationId relation6 = src.AddRelation(node4, node6, "has_special_case");
  NodeId deleted7 = src.AddNode("Признак Вейерштрасса", "model");
  NodeId deleted8 = src.AddNode("Признак Коши", "model");
  [[maybe_unused]] RelationId deleted_rel7 = src.AddRelation(node2, deleted7, "has_special_case");
  [[maybe_unused]] RelationId deleted_rel8 = src.AddRelation(node2, deleted8, "has_special_case");

  Graph dest(src);

  dest.DeleteNodes({deleted5, deleted7, deleted8});
  EXPECT_FALSE(dest.SessionEqual(src));
  EXPECT_THROW(dest.DeleteNodes({deleted5}), ravel::DomainError);
  dest.RestoreNodes({deleted5, deleted7, deleted8});
  dest.RestoreRelations({deleted_rel5, deleted_rel7, deleted_rel8});
  EXPECT_TRUE(dest.SessionEqual(src));
}

TEST(GraphRestoreNodes, ToResurrectRelations) {
  Graph src;
  src.AddRelationType("has_special_case", "#000000", ravel::Arrow::solid, false, true);
  src.AddRelationType("boils_down_to", "#3ba895", ravel::Arrow::solid, false, true);
  src.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  NodeId node1 = src.AddNode("Числовой ряд", "model");
  NodeId node2 = src.AddNode("Функциональный ряд", "model");
  [[maybe_unused]] NodeId node3 = src.AddNode("Ряд", "model");
  src.AddRelation(node3, node1, "has_special_case");
  src.AddRelation(node3, node2, "has_special_case");
  [[maybe_unused]] RelationId relation3 = src.AddRelation(node2, node1, "boils_down_to");
  NodeId node4 = src.AddNode("Признак Дирихле", "model");
  NodeId node5 = src.AddNode("Признак Лейбница", "model");
  NodeId node6 = src.AddNode("Признак Абеля", "model");
  [[maybe_unused]] RelationId relation4 = src.AddRelation(node1, node4, "has_special_case");
  RelationId deleted_rel5 = src.AddRelation(node4, node5, "has_special_case");
  [[maybe_unused]] RelationId relation6 = src.AddRelation(node4, node6, "has_special_case");
  NodeId node7 = src.AddNode("Признак Вейерштрасса", "model");
  NodeId node8 = src.AddNode("Признак Коши", "model");
  [[maybe_unused]] RelationId deleted_rel7 = src.AddRelation(node2, node7, "has_special_case");
  [[maybe_unused]] RelationId deleted_rel8 = src.AddRelation(node2, node8, "has_special_case");

  Graph dest(src);

  dest.DeleteRelations({deleted_rel5, deleted_rel7, deleted_rel8});
  EXPECT_FALSE(dest.SessionEqual(src));
  EXPECT_THROW(dest.DeleteRelations({deleted_rel7}), ravel::DomainError);
  dest.RestoreRelations({deleted_rel5, deleted_rel7, deleted_rel8});
  EXPECT_TRUE(dest.SessionEqual(src));
}

TEST(GraphFromSnapshot, PositionsCountMismatch) {
  // ADR-003: секция позиций параллельна nodes, строго. Рассинхрон в любую
  // сторону — битый снимок: раньше доходило до разреженного positions_ и
  // падало в GetPosition UB.
  auto make_src = [](std::size_t pos_count) {
    GraphSnapshot src;
    src.next_id_node = 3;
    src.next_id_relation = 1;
    src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
    src.nodes.emplace_back(1, "Ряд Дирихле", "model");
    src.nodes.emplace_back(2, "Гармонический ряд", "model");
    for (std::size_t i = 0; i < pos_count; ++i) {
      src.positions.push_back(std::nullopt);
    }
    return src;
  };
  EXPECT_THROW(Graph::FromSnapshot(make_src(1)), std::runtime_error);  // меньше узлов
  EXPECT_THROW(Graph::FromSnapshot(make_src(3)), std::runtime_error);  // больше узлов
  EXPECT_NO_THROW(Graph::FromSnapshot(make_src(2)));                   // ровно — грузится
}

TEST(GraphFromSnapshot, NonFinitePosition) {
  // ADR-003: nan/inf в позиции — битые данные. JSON nan/inf не умеет, поэтому
  // дефект reachable только на уровне снапшота (Position — агрегат из двух
  // double, конструктор ничего не проверяет).
  auto make_src = [](double x, double y) {
    GraphSnapshot src;
    src.next_id_node = 2;
    src.next_id_relation = 1;
    src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
    src.nodes.emplace_back(1, "Ряд Дирихле", "model");
    src.positions.push_back(ravel::Position{x, y});
    return src;
  };
  constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
  constexpr double kInf = std::numeric_limits<double>::infinity();
  EXPECT_THROW(Graph::FromSnapshot(make_src(kNan, 0.0)), std::runtime_error);
  EXPECT_THROW(Graph::FromSnapshot(make_src(0.0, kNan)), std::runtime_error);
  EXPECT_THROW(Graph::FromSnapshot(make_src(kInf, 0.0)), std::runtime_error);
  EXPECT_THROW(Graph::FromSnapshot(make_src(0.0, -kInf)), std::runtime_error);
}

TEST(GraphToSnapshot, PositionsParallelToLiveNodes) {
  // Регрессия для бага ADR-003: ToSnapshot обязан нести позиции живых узлов
  // параллельно nodes. Пропуск здесь = тихая потеря ручного размещения при
  // сохранении и разреженный positions_ после загрузки.
  Graph g;
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  NodeId keep = g.AddNode("Числовой ряд", "model");
  NodeId moved = g.AddNode("Функциональный ряд", "model");
  NodeId dead = g.AddNode("Признак Лейбница", "model");
  g.MoveNode(moved, {10.0, 20.0});
  g.DeleteNodes({dead});

  GraphSnapshot dest = g.ToSnapshot();
  ASSERT_EQ(dest.nodes.size(), 2);
  ASSERT_EQ(dest.positions.size(), dest.nodes.size());
  EXPECT_EQ(dest.nodes[0].id, keep);
  EXPECT_EQ(dest.positions[0], std::nullopt);  // keep не двигали
  EXPECT_EQ(dest.nodes[1].id, moved);
  EXPECT_EQ(dest.positions[1].value(), ravel::Position(10.0, 20.0));
}

TEST(GraphRestoreNodes, PositionSurvivesDeleteRestore) {
  // ADR-003, следствие 4: кадастр позиций переживает анабиоз — undo удаления
  // возвращает узлу его ручное размещение.
  Graph g;
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  [[maybe_unused]] NodeId a = g.AddNode("Числовой ряд", "model");
  NodeId b = g.AddNode("Функциональный ряд", "model");
  g.MoveNode(b, {42.0, -7.5});
  Graph before = g;

  g.DeleteNodes({b});
  EXPECT_THROW((void)g.GetPosition(b), ravel::DomainError);  // зомби недоступен
  g.RestoreNodes({b});
  EXPECT_EQ(g.GetPosition(b).value(), ravel::Position(42.0, -7.5));
  EXPECT_TRUE(g.SessionEqual(before));  // вся сессия, включая positions_, вернулась
}

TEST(GraphRestore, UnifiedRestoreRestoresBatchWithoutManualOrder) {
  Graph g;
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  g.AddRelationType("is_a", "#000000", ravel::Arrow::solid, false, false);
  const NodeId a = g.AddNode("A", "model");
  const NodeId b = g.AddNode("B", "model");
  [[maybe_unused]] const RelationId r = g.AddRelation(a, b, "is_a");
  const Graph before = g;

  const std::set<RelationId> deleted_rels = g.Delete({a, b}, {});
  ASSERT_FALSE(g.HasNode(a));
  ASSERT_FALSE(g.HasRelation(r));

  g.Restore({b, a, b}, deleted_rels);  // std::set removes duplicates; nodes restored first
  EXPECT_TRUE(g.SessionEqual(before));
}

TEST(GraphRestore, DelegatesThrowDomainErrorOnInvalidOrAliveIds) {
  Graph g;
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  g.AddRelationType("is_a", "#000000", ravel::Arrow::solid, false, false);
  const NodeId a = g.AddNode("A", "model");
  const NodeId b = g.AddNode("B", "model");
  const RelationId r = g.AddRelation(a, b, "is_a");

  EXPECT_THROW(g.RestoreNodes({999999}), ravel::DomainError);
  EXPECT_THROW(g.RestoreRelations({999999}), ravel::DomainError);
  EXPECT_THROW(g.RestoreNodes({a}), ravel::DomainError);      // already Alive
  EXPECT_THROW(g.RestoreRelations({r}), ravel::DomainError);  // already Alive
}

TEST(GraphRestore, InvalidIdInBatchRestoresNothing) {
  Graph g;
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  g.AddRelationType("is_a", "#000000", ravel::Arrow::solid, false, false);
  const NodeId a = g.AddNode("A", "model");
  const NodeId b = g.AddNode("B", "model");
  [[maybe_unused]] const RelationId r = g.AddRelation(a, b, "is_a");

  g.DeleteNodes({a});
  const Graph after_delete = g;

  // a is valid and Restorable, but the bad relation id must reject the whole batch.
  EXPECT_THROW(g.Restore({a}, {999999}), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(after_delete));
  EXPECT_FALSE(g.HasNode(a));

  // Mixing Restorable a with Alive b is rejected atomically as well.
  EXPECT_THROW(g.Restore({a, b}, {}), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(after_delete));
}

TEST(GraphRestore, RelationEndpointMustBeAliveOrInSameBatch) {
  Graph g;
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  g.AddRelationType("is_a", "#000000", ravel::Arrow::solid, false, false);
  const NodeId a = g.AddNode("A", "model");
  const NodeId b = g.AddNode("B", "model");
  const RelationId r = g.AddRelation(a, b, "is_a");
  const Graph before = g;

  g.DeleteNodes({a});  // r cascades to Restorable, endpoint a is not Alive
  const Graph after_delete = g;
  EXPECT_THROW(g.RestoreRelations({r}), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(after_delete));

  g.Restore({a}, {r});  // endpoint supplied in the same batch -> valid
  EXPECT_TRUE(g.SessionEqual(before));
}

namespace {

constexpr std::uint64_t kMaxEntities = 1'000'000;

GraphSnapshot SnapshotWithTypes() {
  GraphSnapshot src;
  src.ontology_node.emplace("nt", ravel::NodeTypeSnapshot("#112233", "rect", "#445566"));
  src.ontology_relation.emplace("rt", RelationTypeSnapshot("#112233", "solid", false, true));
  return src;
}

Graph GraphAtNodeLimit() {
  auto src = SnapshotWithTypes();
  src.next_id_node = kMaxEntities - 1;
  return Graph::FromSnapshot(src);
}

Graph GraphAtRelationLimit() {
  auto src = SnapshotWithTypes();
  src.next_id_node = 2;
  src.next_id_relation = kMaxEntities - 1;
  src.nodes.emplace_back(1, "n", "nt");
  src.positions.push_back(std::nullopt);
  return Graph::FromSnapshot(src);
}

void ExpectSnapshotError(const GraphSnapshot& src, const char* message) {
  try {
    (void)Graph::FromSnapshot(src);
    FAIL() << "Graph::FromSnapshot unexpectedly accepted malformed input";
  } catch (const std::runtime_error& e) {
    EXPECT_STREQ(e.what(), message);
  }
}

}  // namespace

TEST(GraphValidation, DuplicateOntologyTypesThrow) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, true);
  // Same name with a DIFFERENT visual style still fails on key uniqueness.
  EXPECT_THROW(g.AddNodeType("nt", "#112234", ravel::Shape::rect, "#445566"), ravel::DomainError);
  EXPECT_THROW(g.AddRelationType("rt", "#112234", ravel::Arrow::solid, false, true),
               ravel::DomainError);
}

TEST(GraphValidation, VisuallyIdenticalOntologyTypesThrow) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, true);

  // Same visual style under a new name is rejected for both dictionaries.
  EXPECT_THROW(g.AddNodeType("nt2", "#112233", ravel::Shape::rect, "#445566"), ravel::DomainError);
  // transitive does not affect appearance: same color/arrow/symmetric still fails.
  EXPECT_THROW(g.AddRelationType("rt2", "#112233", ravel::Arrow::solid, false, false),
               ravel::DomainError);

  // Changing any visual parameter (frame_color, shape, symmetric) makes the type allowed.
  EXPECT_NO_THROW(g.AddNodeType("nt3", "#112233", ravel::Shape::rect, "#445567"));
  EXPECT_NO_THROW(g.AddNodeType("nt4", "#112233", ravel::Shape::oval, "#445566"));
  EXPECT_NO_THROW(g.AddRelationType("rt3", "#112233", ravel::Arrow::dashed, false, true));
  EXPECT_NO_THROW(g.AddRelationType("rt4", "#112233", ravel::Arrow::solid, true, true));
}

TEST(GraphValidation, NodeTypeFieldsArePublic) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rounded_rect, "#445566");

  const NodeType& type = g.ResolveNode("nt");
  EXPECT_EQ(type.color, "#112233");
  EXPECT_EQ(type.shape, ravel::Shape::rounded_rect);
  EXPECT_EQ(type.frame_color, "#445566");
}

TEST(GraphValidation, RelationTypeFieldsArePublic) {
  Graph g;
  g.AddRelationType("rt", "#112233", ravel::Arrow::dashed, true, false);

  const RelationType& type = g.ResolveRelation("rt");
  EXPECT_EQ(type.color, "#112233");
  EXPECT_EQ(type.arrow, ravel::Arrow::dashed);
  EXPECT_TRUE(type.symmetric);
  EXPECT_FALSE(type.transitive);
}

TEST(GraphValidation, UnknownOntologyNamesThrowDomainError) {
  Graph g;
  EXPECT_THROW((void)g.ResolveNode("unknown"), ravel::DomainError);
  EXPECT_THROW((void)g.ResolveRelation("unknown"), ravel::DomainError);
}

TEST(GraphValidation, InvalidRelationTypeDefinitionsThrow) {
  Graph g;
  EXPECT_THROW(g.AddRelationType("rt", "invalid", ravel::Arrow::solid, false, true),
               ravel::DomainError);
}

TEST(GraphFromSnapshot, InvalidRelationTypeDefinitionsThrow) {
  GraphSnapshot src;
  src.ontology_relation.emplace("rt", RelationTypeSnapshot{"invalid", "solid", false, true});
  EXPECT_THROW(Graph::FromSnapshot(src), std::runtime_error);

  src.ontology_relation["rt"] = RelationTypeSnapshot{"#112233", "invalid", false, true};
  EXPECT_THROW(Graph::FromSnapshot(src), std::runtime_error);
}

TEST(GraphValidation, InvalidNodeTypeDefinitionsThrow) {
  Graph g;
  EXPECT_THROW(g.AddNodeType("nt", "invalid", ravel::Shape::rect, "#445566"), ravel::DomainError);
  EXPECT_THROW(g.AddNodeType("nt", "#112233", ravel::Shape::rect, "invalid"), ravel::DomainError);
}

TEST(GraphFromSnapshot, InvalidNodeTypeDefinitionsThrow) {
  GraphSnapshot src;
  src.ontology_node.emplace("nt", ravel::NodeTypeSnapshot{"invalid", "rect", "#445566"});
  EXPECT_THROW(Graph::FromSnapshot(src), std::runtime_error);

  src.ontology_node["nt"] = ravel::NodeTypeSnapshot{"#112233", "rect", "invalid"};
  EXPECT_THROW(Graph::FromSnapshot(src), std::runtime_error);

  src.ontology_node["nt"] = ravel::NodeTypeSnapshot{"#112233", "invalid", "#445566"};
  EXPECT_THROW(Graph::FromSnapshot(src), std::runtime_error);
}

TEST(GraphFromSnapshot, VisuallyIdenticalOntologyTypesThrow) {
  GraphSnapshot nodes_src;
  nodes_src.ontology_node.emplace("a", ravel::NodeTypeSnapshot{"#112233", "rect", "#445566"});
  nodes_src.ontology_node.emplace("b", ravel::NodeTypeSnapshot{"#112233", "rect", "#445566"});
  EXPECT_THROW(Graph::FromSnapshot(nodes_src), std::runtime_error);

  GraphSnapshot rel_src;
  rel_src.ontology_relation.emplace("r1",
                                    ravel::RelationTypeSnapshot{"#112233", "solid", true, false});
  // Same color/arrow/symmetric, differs only in transitive -> still visually identical.
  rel_src.ontology_relation.emplace("r2",
                                    ravel::RelationTypeSnapshot{"#112233", "solid", true, true});
  EXPECT_THROW(Graph::FromSnapshot(rel_src), std::runtime_error);

  // Differing symmetric flag makes relation types visually distinct and loadable.
  rel_src.ontology_relation["r2"].symmetric = false;
  EXPECT_NO_THROW(Graph::FromSnapshot(rel_src));
}

TEST(GraphValidation, UnknownIdsAndInvalidChangeSizeThrow) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, true);
  const auto id = g.AddNode("n", "nt");

  EXPECT_THROW((void)g.GetNode(42), ravel::DomainError);
  EXPECT_THROW((void)g.ChangeRelation(42, "rt", "description"), ravel::DomainError);
  EXPECT_THROW((void)g.ChangeNode(id, "n", "nt", "", 0), ravel::DomainError);
}

TEST(GraphValidation, DirectNoOpChangesReturnPreviousEntity) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, true);
  const auto id = g.AddNode("n", "nt", "description", 2);
  const auto rid = g.AddRelation(id, id, "rt", "relation description");

  const auto node = g.ChangeNode(id, "n", "nt", "description", 2);
  EXPECT_EQ(node, g.GetNode(id));
  const auto relation = g.ChangeRelation(rid, "rt", "relation description");
  EXPECT_EQ(relation, g.GetRelation(rid));
}

TEST(GraphValidation, NodeCounterLimitIsEnforced) {
  auto g = GraphAtNodeLimit();
  ASSERT_EQ(g.AddNode("last", "nt"), kMaxEntities - 1);
  EXPECT_THROW(g.AddNode("overflow", "nt"), ravel::DomainError);
}

TEST(GraphValidation, RelationCounterLimitIsEnforced) {
  auto g = GraphAtRelationLimit();
  ASSERT_EQ(g.AddRelation(1, 1, "rt"), kMaxEntities - 1);
  EXPECT_THROW(g.AddRelation(1, 1, "rt"), ravel::DomainError);
}

TEST(GraphFromSnapshot, RejectsInvalidRelationCounterAndEntityCounters) {
  {
    auto src = SnapshotWithTypes();
    src.nodes.emplace_back(1, "n", "nt");
    src.positions.push_back(std::nullopt);
    ExpectSnapshotError(src, "Graph::FromSnapshot Graph with next_id_node = 0 has nodes/relations");
  }
  {
    auto src = SnapshotWithTypes();
    src.next_id_node = 2;
    src.nodes.emplace_back(1, "n", "nt");
    src.positions.push_back(std::nullopt);
    src.relations.emplace_back(1, 1, 1, "rt");
    ExpectSnapshotError(src, "Graph::FromSnapshot Graph with next_id_relation = 0 has relations");
  }
}

TEST(GraphFromSnapshot, RejectsRelationIdBeyondNextId) {
  auto src = SnapshotWithTypes();
  src.next_id_node = 2;
  src.next_id_relation = 2;
  src.nodes.emplace_back(1, "n", "nt");
  src.positions.push_back(std::nullopt);
  src.relations.emplace_back(2, 1, 1, "rt");
  ExpectSnapshotError(src, "Graph::FromSnapshot relation with id >= next_id");
}
