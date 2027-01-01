#ifdef _MSC_VER
#pragma warning(disable : 26495 26439)
#endif

#include "graph.hpp"

#include "allowed_cycles.hpp"

#include <algorithm>
#include <limits>
#include <string>
#include <variant>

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
  const Graph before = g;
  EXPECT_THROW(g.AddNode("Сложение", "function"),
               ravel::DomainError);  // инвариант 5: тип есть в словаре
  EXPECT_TRUE(g.SessionEqual(before));
  EXPECT_EQ(id, 0);
  EXPECT_TRUE(g.HasNode(id));
  EXPECT_EQ(g.GetNode(id).type, "model");
  EXPECT_EQ(g.NodeSlotCount(), id + 1);

  EXPECT_THROW(g.AddNode("Математика", "model", "царица наук", -467.0), ravel::DomainError);
  EXPECT_THROW(
      g.AddNode("Математика", "model", "царица наук", std::numeric_limits<double>::infinity()),
      ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));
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
  EXPECT_EQ(g.GetPosition(0), pos);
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
  const Graph before = g;

  EXPECT_THROW(g.AddRelation(from, 3, "has_special_case"),
               ravel::DomainError);  // инвариант 4: from и to существуют
  EXPECT_THROW(g.AddRelation(5, to, "has_special_case"),
               ravel::DomainError);  // инвариант 4: from и to существуют
  EXPECT_THROW(g.AddRelation(from, to, "is_a"),
               ravel::DomainError);  // инвариант  5: тип есть в словаре
  EXPECT_TRUE(g.SessionEqual(before));

  EXPECT_EQ(id, 0);
  EXPECT_TRUE(g.HasRelation(id));
  EXPECT_FALSE(g.HasRelation(std::numeric_limits<RelationId>::max()));
  EXPECT_EQ(g.ResolveRelationId(from, to, "has_special_case"), id);
  EXPECT_EQ(g.RelationSlotCount(), id + 1);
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
  const Graph after_delete = g;
  EXPECT_FALSE(g.HasNode(from));
  EXPECT_FALSE(g.HasRelation(id1));
  EXPECT_FALSE(g.HasRelation(id2));
  EXPECT_THROW((void)g.GetRelation(id1), ravel::DomainError);  // (void): [[nodiscard]] + -Werror
  EXPECT_THROW((void)g.GetRelation(id2), ravel::DomainError);  // (void): [[nodiscard]] + -Werror
  EXPECT_TRUE(g.SessionEqual(after_delete));
  EXPECT_TRUE(g.HasNode(to1) && g.HasNode(to2));
  EXPECT_EQ(g.NodeSlotCount(), to2 + 1);  // слоты не переиспользуются
}

TEST(GraphMoveNode, SetNewHandPosition) {
  Graph g;
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  NodeId id = g.AddNode("Датчик Холла", "model", "лаба по физике", 1);
  EXPECT_EQ(g.GetPosition(id), ravel::Position(0.0, 0.0));  // позиция по умолчанию
  g.MoveNode(id, {100.0, 100.0});
  EXPECT_EQ(g.GetPosition(id), ravel::Position(100.0, 100.0));
  const ravel::Position prev = g.MoveNode(id, {-100, -100});
  EXPECT_EQ(prev, ravel::Position(100.0, 100.0));
  EXPECT_TRUE(g.HasNode(id));

  NodeId temp = g.AddNode("Коаксильный кабель", "model");
  g.DeleteNodes({temp});
  const Graph after_delete = g;
  EXPECT_THROW(g.MoveNode(temp, {-100, 100}), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(after_delete));

  NodeId primitive = g.AddNode("Магнитное поле", "model");
  // Регрессия: у нового узла всегда есть позиция, MoveNode возвращает {0,0} без исключения.
  EXPECT_EQ(g.MoveNode(primitive, {30.0, 20.0}), ravel::Position(0.0, 0.0));
}

TEST(GraphMoveNode, NonFiniteCoordinatesLeavePositionUnchanged) {
  Graph g;
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  const NodeId id = g.AddNode("A", "model");
  g.MoveNode(id, {10.0, 20.0});
  const Graph before = g;
  constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
  constexpr double kInf = std::numeric_limits<double>::infinity();

  EXPECT_THROW(g.MoveNode(id, {kNan, 0.0}), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));
  EXPECT_THROW(g.MoveNode(id, {0.0, kNan}), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));
  EXPECT_THROW(g.MoveNode(id, {kInf, 0.0}), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));
  EXPECT_THROW(g.MoveNode(id, {0.0, -kInf}), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));
}

TEST(OntologyFromSnapshot, AccumulatesInvalidTypesWithoutThrowing) {
  const ravel::NodeTypeSnapshots nodes{
      {"bad_shape", ravel::NodeTypeSnapshot{"#112233", "triangle", "#445566"}},
      {"bad_color", ravel::NodeTypeSnapshot{"red", "rect", "#445566"}},
  };
  const ravel::RelationTypeSnapshots rels{
      {"bad_arrow", ravel::RelationTypeSnapshot{"#112233", "curve", false, true}},
      {"ok_arrow", ravel::RelationTypeSnapshot{"#112233", "solid", false, true}},
  };
  const auto res = ravel::Ontology::FromSnapshot(nodes, rels);
  ASSERT_FALSE(res.has_value());
  ASSERT_EQ(res.error().errors.size(), 3u);
  EXPECT_EQ(res.error().errors[0].code, ravel::OntologyErrorCode::InvalidColor);
  EXPECT_EQ(res.error().errors[1].code, ravel::OntologyErrorCode::InvalidShape);
  EXPECT_EQ(res.error().errors[2].code, ravel::OntologyErrorCode::InvalidArrow);
  EXPECT_TRUE(res.error().partial.HasRelationType("ok_arrow"));
  EXPECT_FALSE(res.error().partial.HasNodeType("bad_color"));
}

TEST(OntologyFromSnapshot, VisualDuplicatesUseDistinctCodesAndFiveArgs) {
  const ravel::NodeTypeSnapshots nodes{
      {"a", ravel::NodeTypeSnapshot{"#112233", "rect", "#445566"}},
      {"b", ravel::NodeTypeSnapshot{"#112233", "rect", "#445566"}},
  };
  const ravel::RelationTypeSnapshots rels{
      {"r1", ravel::RelationTypeSnapshot{"#112233", "solid", true, false}},
      {"r2", ravel::RelationTypeSnapshot{"#112233", "solid", true, true}},
  };
  const auto res = ravel::Ontology::FromSnapshot(nodes, rels);
  ASSERT_FALSE(res.has_value());
  ASSERT_EQ(res.error().errors.size(), 2u);
  const auto& node_err = res.error().errors[0];
  EXPECT_EQ(node_err.code, ravel::OntologyErrorCode::VisuallyIdenticalNode);
  EXPECT_EQ(node_err.args.size(), 5u);
  EXPECT_EQ(std::get<std::string>(node_err.args[4]), "#445566");
  const auto& rel_err = res.error().errors[1];
  EXPECT_EQ(rel_err.code, ravel::OntologyErrorCode::VisuallyIdenticalRelation);
  ASSERT_EQ(rel_err.args.size(), 5u);
  EXPECT_EQ(std::get<std::uint64_t>(rel_err.args[4]), 1u);
}

TEST(GraphFromSnapshot, ValidGraphWithCorrectInvariantsAndHoles) {
  GraphSnapshot src;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 2;
  const NodeId kAliveNode3 = 5;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "model");
  const double size = 4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  const ravel::Position pos{4.0, 8.0};
  src.nodes.back().position = pos;
  src.nodes.emplace_back(kAliveNode3, "Телескопический ряд", "model");
  src.nodes.back().position = pos;
  const RelationId kAliveRelation = 3;
  src.relations.emplace_back(kAliveRelation, kAliveNode1, kAliveNode2, "has_special_case");

  Graph g = Graph::FromSnapshot(src).value();
  EXPECT_EQ(g.NodeSlotCount(), 6);
  EXPECT_EQ(g.RelationSlotCount(), 4);

  std::map<std::string, NodeType> right_node_types;
  right_node_types.emplace("model", NodeType("#000000", ravel::Shape::rect, "#000000"));
  EXPECT_EQ(g.node_types(), right_node_types);

  std::map<std::string, RelationType> right_relation_types;
  right_relation_types.emplace("has_special_case",
                               RelationType("#000000", ravel::Arrow::solid, false, true));
  EXPECT_EQ(g.relation_types(), right_relation_types);

  for (NodeId id = 0; id < g.NodeSlotCount(); ++id) {
    if (id == kAliveNode1 || id == kAliveNode2 || id == kAliveNode3) {
      EXPECT_TRUE(g.HasNode(id));
    } else {
      EXPECT_FALSE(g.HasNode(id));
    }
  }
  EXPECT_EQ(g.GetNode(kAliveNode1).title, "Ряд Дирихле");
  EXPECT_EQ(g.GetNode(kAliveNode1).type, "model");
  EXPECT_EQ(g.GetNode(kAliveNode2).title, "Гармонический ряд");
  EXPECT_EQ(g.GetNode(kAliveNode2).type, "model");
  EXPECT_EQ(g.GetNode(kAliveNode2).description, "1/n");
  EXPECT_EQ(g.GetNode(kAliveNode2).size, size);
  EXPECT_EQ(g.GetPosition(kAliveNode2), pos);
  EXPECT_EQ(g.GetNode(kAliveNode3).title, "Телескопический ряд");
  EXPECT_EQ(g.GetNode(kAliveNode3).type, "model");

  for (RelationId id = 0; id < g.RelationSlotCount(); ++id) {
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
  Graph g = Graph::FromSnapshot(src).value();
  EXPECT_EQ(g.NodeSlotCount(), 0);
  EXPECT_EQ(g.RelationSlotCount(), 0);
  const std::map<std::string, NodeType> empty_node_type;
  EXPECT_EQ(g.node_types(), empty_node_type);
  const std::map<std::string, RelationType> empty_relation_type;
  EXPECT_EQ(g.relation_types(), empty_relation_type);
  EXPECT_FALSE(g.HasNode(0));
  EXPECT_FALSE(g.HasNode(1));
  EXPECT_FALSE(g.HasRelation(0));
}

TEST(GraphFromSnapshot, NodeZeroRoundTrip) {
  GraphSnapshot src;
  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.nodes.emplace_back(0, "Нулевой", "model");
  const ravel::Position pos{3.0, 4.0};
  src.nodes.back().position = pos;

  Graph g = Graph::FromSnapshot(src).value();
  ASSERT_TRUE(g.HasNode(0));
  EXPECT_EQ(g.GetNode(0).title, "Нулевой");
  EXPECT_EQ(g.GetPosition(0), pos);

  const GraphSnapshot dest = g.ToSnapshot();
  EXPECT_EQ(g.NodeSlotCount(), 1);
  EXPECT_EQ(dest.nodes, src.nodes);
  EXPECT_TRUE(g.SessionEqual(Graph::FromSnapshot(dest).value()));
}

TEST(GraphFromSnapshot, RelationZeroRoundTrip) {
  GraphSnapshot src;
  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("is_a", RelationTypeSnapshot("#000000", "solid", false, true));
  src.nodes.emplace_back(0, "Нулевой", "model");
  src.relations.emplace_back(0, 0, 0, "is_a");

  Graph g = Graph::FromSnapshot(src).value();
  ASSERT_TRUE(g.HasRelation(0));
  EXPECT_EQ(g.GetRelation(0).from, 0);
  EXPECT_EQ(g.GetRelation(0).to, 0);

  std::vector<RelationId> live_ids;
  g.ForEachLiveRelation([&live_ids](RelationId id, const Relation&) {
    live_ids.push_back(id);
    return true;
  });
  EXPECT_EQ(live_ids, std::vector<RelationId>{0});

  const GraphSnapshot dest = g.ToSnapshot();
  EXPECT_EQ(g.RelationSlotCount(), 1);
  EXPECT_EQ(dest.relations, src.relations);
  EXPECT_TRUE(g.SessionEqual(Graph::FromSnapshot(dest).value()));
}

TEST(GraphFromSnapshot, TypesOnlyEmptySnapshotRoundTrip) {
  GraphSnapshot src;
  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("is_a", RelationTypeSnapshot("#000000", "solid", false, true));

  const GraphSnapshot dest = Graph::FromSnapshot(src).value().ToSnapshot();
  EXPECT_EQ(dest.ontology_node, src.ontology_node);
  EXPECT_EQ(dest.ontology_relation, src.ontology_relation);
  EXPECT_TRUE(dest.nodes.empty());
  EXPECT_TRUE(dest.relations.empty());
}

TEST(GraphFromSnapshot, HistoricalDeadSlotCannotBeRestored) {
  // Дырка внутри диапазона: живой узел id=1 задаёт 2 слота, слот 0 остаётся Dead.
  GraphSnapshot src;
  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.nodes.emplace_back(1, "Живой", "model");

  Graph g = Graph::FromSnapshot(src).value();
  const Graph before = g;

  EXPECT_TRUE(g.HasNode(1));
  ASSERT_FALSE(g.HasNode(0));
  EXPECT_THROW(g.RestoreNodes({0}), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));
}

TEST(GraphFromSnapshot, HistoricalDeadRelationSlotCannotBeRestored) {
  GraphSnapshot src;
  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("is_a", RelationTypeSnapshot("#000000", "solid", false, true));
  src.nodes.emplace_back(0, "Нулевой", "model");
  src.relations.emplace_back(1, 0, 0, "is_a");

  Graph g = Graph::FromSnapshot(src).value();
  const Graph before = g;

  EXPECT_TRUE(g.HasRelation(1));
  ASSERT_FALSE(g.HasRelation(0));
  EXPECT_THROW(g.RestoreRelations({0}), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));
}

TEST(GraphFromSnapshot, NonPositiveNodeSize) {
  // Node — DTO без собственных инвариантов; граница FromSnapshot обязана
  // отклонить некорректный размер до построения Graph.
  GraphSnapshot src;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 2;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "model");
  const double size = -4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);

  EXPECT_FALSE(Graph::FromSnapshot(src).has_value());
}

TEST(GraphFromSnapshot, InvalidNodeType) {
  GraphSnapshot src;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 2;
  const NodeId kAliveNode3 = 5;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "mod");
  const double size = 4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  const ravel::Position hand_position{4.0, 8.0};
  src.nodes.back().position = hand_position;
  src.nodes.emplace_back(kAliveNode3, "Телескопический ряд", "model");
  const RelationId kAliveRelation = 3;
  src.relations.emplace_back(kAliveRelation, kAliveNode1, kAliveNode2, "has_special_case");

  EXPECT_FALSE(Graph::FromSnapshot(src).has_value());
}

TEST(GraphFromSnapshot, InvalidRelationType) {
  GraphSnapshot src;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 2;
  const NodeId kAliveNode3 = 5;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "model");
  const double size = 4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  const ravel::Position hand_position{4.0, 8.0};
  src.nodes.back().position = hand_position;
  src.nodes.emplace_back(kAliveNode3, "Телескопический ряд", "model");
  const RelationId kAliveRelation = 3;
  src.relations.emplace_back(kAliveRelation, kAliveNode1, kAliveNode2, "has_ecial_case");

  EXPECT_FALSE(Graph::FromSnapshot(src).has_value());
}

TEST(GraphFromSnapshot, RelationToNonExistentTo) {
  GraphSnapshot src;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 2;
  const NodeId kAliveNode3 = 5;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "model");
  const double size = 4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  src.nodes.emplace_back(kAliveNode3, "Телескопический ряд", "model");
  const RelationId kAliveRelation = 3;
  const NodeId kDead = 56;
  src.relations.emplace_back(kAliveRelation, kAliveNode1, kDead, "has_special_case");

  EXPECT_FALSE(Graph::FromSnapshot(src).has_value());
}

TEST(GraphFromSnapshot, RelationToNonExistentFrom) {
  GraphSnapshot src;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 2;
  const NodeId kAliveNode3 = 5;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "model");
  const double size = 4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  src.nodes.emplace_back(kAliveNode3, "Телескопический ряд", "model");
  const RelationId kAliveRelation = 3;
  const NodeId kDead = 56;

  src.relations.emplace_back(kAliveRelation, kDead, kAliveNode2, "has_special_case");

  EXPECT_FALSE(Graph::FromSnapshot(src).has_value());
}

TEST(GraphFromSnapshot, RepeatedIdNode) {
  GraphSnapshot src;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 5;
  const NodeId kAliveNode3 = 5;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "model");
  const double size = 4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  src.nodes.emplace_back(kAliveNode3, "Телескопический ряд", "model");
  const RelationId kAliveRelation = 3;
  src.relations.emplace_back(kAliveRelation, kAliveNode1, kAliveNode2, "has_special_case");

  EXPECT_FALSE(Graph::FromSnapshot(src).has_value());
}

TEST(GraphFromSnapshot, RepeatedIdRelation) {
  GraphSnapshot src;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  const NodeId kAliveNode1 = 1;
  const NodeId kAliveNode2 = 2;
  const NodeId kAliveNode3 = 5;
  src.nodes.emplace_back(kAliveNode1, "Ряд Дирихле", "model");
  const double size = 4.0;
  src.nodes.emplace_back(kAliveNode2, "Гармонический ряд", "model", "1/n", size);
  src.nodes.emplace_back(kAliveNode3, "Телескопический ряд", "model");
  const RelationId kAliveRelation = 3;
  src.relations.emplace_back(kAliveRelation, kAliveNode1, kAliveNode2, "has_special_case");
  src.relations.emplace_back(kAliveRelation, kAliveNode1, kAliveNode3, "has_special_case");

  EXPECT_FALSE(Graph::FromSnapshot(src).has_value());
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
  src.ForEachLiveNode([&live_node_ids](NodeId id, const Node&) {
    live_node_ids.push_back(id);
    return true;
  });
  src.ForEachLiveRelation([&live_relation_ids](RelationId id, const Relation&) {
    live_relation_ids.push_back(id);
    return true;
  });

  std::vector<NodeId> expected_live_node_id({0, 1, 2, 3, 5});
  std::vector<RelationId> expected_live_relation_id({0, 1, 2, 3, 5});
  EXPECT_EQ(live_node_ids, expected_live_node_id);
  EXPECT_EQ(live_relation_ids, expected_live_relation_id);

  const NodeId search_for_id = 3;
  Node search_for{};
  bool found_node = false;
  src.ForEachLiveNode([&search_for, &found_node, search_for_id](NodeId id, const Node& node) {
    if (search_for_id == id) {
      search_for = node;
      found_node = true;
      return false;
    } else {
      return true;
    }
  });
  EXPECT_TRUE(found_node);
  EXPECT_EQ(search_for.title, "Признак Дирихле");
  EXPECT_EQ(search_for.type, "model");

  const RelationId search_for_id_r = 3;
  Relation search_for_r{};
  bool found_rel = false;
  src.ForEachLiveRelation(
      [&search_for_r, &found_rel, search_for_id_r](RelationId id, const Relation& relation) {
        if (search_for_id_r == id) {
          search_for_r = relation;
          found_rel = true;
          return false;
        } else {
          return true;
        }
      });
  EXPECT_TRUE(found_rel);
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

  ravel::NodeTypeSnapshots right_ontology_node{{"model", {"#4A90D9", "rect", "#000000"}}};
  ravel::RelationTypeSnapshots right_ontology_relation{
      {"boils_down_to", {"#3BA895", "solid", false, true}},
      {"has_special_case", {"#000000", "solid", false, true}}};
  std::vector<ravel::NodeSnapshot> right_nodes;
  right_nodes.emplace_back(node1, "Числовой ряд", "model");
  right_nodes.emplace_back(node2, "Функциональный ряд", "model");
  right_nodes.emplace_back(node3, "Ряд", "model");
  right_nodes.emplace_back(node4, "Признак Дирихле", "model");
  right_nodes.emplace_back(node6, "Признак Абеля", "model");
  std::vector<ravel::RelationSnapshot> right_relations;
  right_relations.emplace_back(0, node3, node1, "has_special_case");
  right_relations.emplace_back(1, node3, node2, "has_special_case");
  right_relations.emplace_back(relation3, node2, node1, "boils_down_to");
  right_relations.emplace_back(relation4, node1, node4, "has_special_case");
  right_relations.emplace_back(relation6, node4, node6, "has_special_case");

  GraphSnapshot dest = src.ToSnapshot();
  EXPECT_EQ(dest.ontology_node, right_ontology_node);
  EXPECT_EQ(dest.ontology_relation, right_ontology_relation);

  EXPECT_EQ(dest.nodes, right_nodes);
  EXPECT_EQ(dest.relations, right_relations);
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
  const Graph after_delete = g;
  EXPECT_THROW(g.DeleteRelations({deleted}), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(after_delete));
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
  const Graph after_delete = g;
  EXPECT_THROW(g.DeleteNodes({big}), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(after_delete));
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
  const Graph after_delete = g;
  EXPECT_THROW((void)g.Delete({a}, {}), ravel::DomainError);
  EXPECT_THROW((void)g.Delete({}, {r}), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(after_delete));
}

TEST(GraphFromSnapshot, UnsortedIdsSizeSlotsByMaxId) {
  // Порядок id в снимке не важен: число слотов определяется максимальным id (7 -> 8 слотов),
  // а не позицией последнего элемента (3).
  GraphSnapshot src;
  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  src.nodes.emplace_back(1, "Ряд Дирихле", "model");
  src.nodes.emplace_back(7, "Гармонический ряд", "model");
  src.nodes.emplace_back(3, "Телескопический ряд", "model");
  src.relations.emplace_back(1, 1, 3, "has_special_case");

  Graph g = Graph::FromSnapshot(src).value();
  EXPECT_TRUE(g.HasNode(1) && g.HasNode(7) && g.HasNode(3));
  EXPECT_EQ(g.NodeSlotCount(), 8);
  EXPECT_EQ(g.RelationSlotCount(), 2);
}

TEST(GraphFromSnapshot, UnsortedOrderAccepted) {
  // Порядок id в снимке не контракт (R11, ToSnapshot пишет в порядке access_):
  // несортированный, но валидный снимок обязан грузиться.
  GraphSnapshot src;

  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
  src.ontology_relation.emplace("has_special_case",
                                RelationTypeSnapshot("#000000", "solid", false, true));

  src.nodes.emplace_back(3, "Телескопический ряд", "model");
  src.nodes.emplace_back(1, "Ряд Дирихле", "model");
  src.nodes.emplace_back(2, "Гармонический ряд", "model");
  ravel::Position pos{4.0, 8.0};
  src.nodes.back().position = pos;
  src.relations.emplace_back(1, 1, 2, "has_special_case");

  Graph g = Graph::FromSnapshot(src).value();
  EXPECT_TRUE(g.HasNode(1) && g.HasNode(2) && g.HasNode(3));
  EXPECT_EQ(g.GetNode(1).title, "Ряд Дирихле");
  EXPECT_EQ(g.GetNode(3).title, "Телескопический ряд");
  EXPECT_TRUE(g.HasRelation(1));
  EXPECT_EQ(g.NodeSlotCount(), 4);
  EXPECT_EQ(g.GetPosition(2), pos);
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
  const Graph after_delete = dest;
  EXPECT_FALSE(dest.SessionEqual(src));
  EXPECT_THROW(dest.DeleteNodes({deleted5}), ravel::DomainError);
  EXPECT_TRUE(dest.SessionEqual(after_delete));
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
  const Graph after_delete = dest;
  EXPECT_FALSE(dest.SessionEqual(src));
  EXPECT_THROW(dest.DeleteRelations({deleted_rel7}), ravel::DomainError);
  EXPECT_TRUE(dest.SessionEqual(after_delete));
  dest.RestoreRelations({deleted_rel5, deleted_rel7, deleted_rel8});
  EXPECT_TRUE(dest.SessionEqual(src));
}

TEST(GraphFromSnapshot, NonFinitePosition) {
  // ADR-003: nan/inf в позиции — битые данные. JSON nan/inf не умеет, поэтому
  // дефект reachable только на уровне снапшота (Position — агрегат из двух
  // double, конструктор ничего не проверяет).
  auto make_src = [](double x, double y) {
    GraphSnapshot src;
    src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#000000", "rect", "#000000"));
    src.nodes.emplace_back(1, "Ряд Дирихле", "model");
    src.nodes.back().position = ravel::Position{x, y};
    return src;
  };
  constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
  constexpr double kInf = std::numeric_limits<double>::infinity();
  EXPECT_FALSE(Graph::FromSnapshot(make_src(kNan, 0.0)).has_value());
  EXPECT_FALSE(Graph::FromSnapshot(make_src(0.0, kNan)).has_value());
  EXPECT_FALSE(Graph::FromSnapshot(make_src(kInf, 0.0)).has_value());
  EXPECT_FALSE(Graph::FromSnapshot(make_src(0.0, -kInf)).has_value());
}

TEST(GraphToSnapshot, PositionStoredInNodeSnapshot) {
  // Регрессия для бага ADR-003: ToSnapshot обязан нести позицию внутри снимка
  // живого узла. Пропуск здесь = тихая потеря ручного размещения при сохранении.
  Graph g;
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  NodeId keep = g.AddNode("Числовой ряд", "model");
  NodeId moved = g.AddNode("Функциональный ряд", "model");
  NodeId dead = g.AddNode("Признак Лейбница", "model");
  g.MoveNode(moved, {10.0, 20.0});
  g.DeleteNodes({dead});

  GraphSnapshot dest = g.ToSnapshot();
  ASSERT_EQ(dest.nodes.size(), 2);
  EXPECT_EQ(dest.nodes[0].id, keep);
  EXPECT_EQ(dest.nodes[0].position, ravel::Position(0.0, 0.0));  // keep не двигали
  EXPECT_EQ(dest.nodes[1].id, moved);
  EXPECT_EQ(dest.nodes[1].position, ravel::Position(10.0, 20.0));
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
  const Graph after_delete = g;
  EXPECT_THROW((void)g.GetPosition(b), ravel::DomainError);  // зомби недоступен
  EXPECT_TRUE(g.SessionEqual(after_delete));
  g.RestoreNodes({b});
  EXPECT_EQ(g.GetPosition(b), ravel::Position(42.0, -7.5));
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
  const Graph before = g;

  EXPECT_THROW(g.RestoreNodes({999999}), ravel::DomainError);
  EXPECT_THROW(g.RestoreRelations({999999}), ravel::DomainError);
  EXPECT_THROW(g.RestoreNodes({a}), ravel::DomainError);      // already Alive
  EXPECT_THROW(g.RestoreRelations({r}), ravel::DomainError);  // already Alive
  EXPECT_TRUE(g.SessionEqual(before));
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

void ExpectSnapshotError(const GraphSnapshot& src, const char* expected_context) {
  const auto result = Graph::FromSnapshot(src);
  ASSERT_FALSE(result.has_value());
  ASSERT_FALSE(result.error().empty());
  const auto has_ctx = [&](const auto& list) {
    return std::ranges::any_of(
        list, [&](const auto& e) { return e.context.find(expected_context) != std::string::npos; });
  };
  const bool found = has_ctx(result.error().ontology) || has_ctx(result.error().insert);
  EXPECT_TRUE(found);
}

}  // namespace

TEST(GraphValidation, DuplicateOntologyTypesThrow) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, true);
  const Graph before = g;
  // Same name with a DIFFERENT visual style still fails on key uniqueness.
  EXPECT_THROW(g.AddNodeType("nt", "#112234", ravel::Shape::rect, "#445566"), ravel::DomainError);
  EXPECT_THROW(g.AddRelationType("rt", "#112234", ravel::Arrow::solid, false, true),
               ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));
}

TEST(GraphValidation, VisuallyIdenticalOntologyTypesThrow) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, true);
  const Graph before = g;

  // Same visual style under a new name is rejected for both dictionaries.
  EXPECT_THROW(g.AddNodeType("nt2", "#112233", ravel::Shape::rect, "#445566"), ravel::DomainError);
  // transitive does not affect appearance: same color/arrow/symmetric still fails.
  EXPECT_THROW(g.AddRelationType("rt2", "#112233", ravel::Arrow::solid, false, false),
               ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));

  // Changing any visual parameter (frame_color, shape, symmetric) makes the type allowed.
  EXPECT_NO_THROW(g.AddNodeType("nt3", "#112233", ravel::Shape::rect, "#445567"));
  EXPECT_NO_THROW(g.AddNodeType("nt4", "#112233", ravel::Shape::oval, "#445566"));
  EXPECT_NO_THROW(g.AddRelationType("rt3", "#112233", ravel::Arrow::dashed, false, true));
  EXPECT_NO_THROW(g.AddRelationType("rt4", "#112233", ravel::Arrow::solid, true, true));
}

TEST(GraphValidation, HexColorCaseCanonicalizedBeforeVisualComparison) {
  Graph g;
  g.AddNodeType("nt", "#a1b2c3", ravel::Shape::rect, "#d4e5f6");
  g.AddRelationType("rt", "#0a1b2c", ravel::Arrow::solid, false, true);

  // Хранимые строки и Resolve* всегда канонизированы к верхнему регистру.
  EXPECT_EQ(g.ResolveNode("nt").color, "#A1B2C3");
  EXPECT_EQ(g.ResolveNode("nt").frame_color, "#D4E5F6");
  EXPECT_EQ(g.ResolveRelation("rt").color, "#0A1B2C");

  const Graph before = g;
  EXPECT_THROW(g.AddNodeType("nt2", "#A1B2C3", ravel::Shape::rect, "#D4E5F6"), ravel::DomainError);
  // Совпадение только по цвету рамки тоже обнаруживается независимо от регистра.
  EXPECT_THROW(g.AddNodeType("nt3", "#a1b2C3", ravel::Shape::rect, "#d4e5F6"), ravel::DomainError);
  EXPECT_THROW(g.AddRelationType("rt2", "#0A1B2c", ravel::Arrow::solid, false, false),
               ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));

  // Визуально разные типы в нижнем/смешанном регистре принимаются и сохраняются в каноне.
  EXPECT_NO_THROW(g.AddNodeType("nt_ok", "#a1b2c4", ravel::Shape::rect, "#d4e5f6"));
  EXPECT_EQ(g.ResolveNode("nt_ok").color, "#A1B2C4");

  // Путь через снимок (минуя делегаты Graph) тоже канонизирует и ловит дубль по регистру.
  GraphSnapshot dup_src;
  dup_src.ontology_node.emplace("a", ravel::NodeTypeSnapshot{"#a1b2c3", "rect", "#d4e5f6"});
  dup_src.ontology_node.emplace("b", ravel::NodeTypeSnapshot{"#A1B2C3", "rect", "#D4E5F6"});
  EXPECT_FALSE(Graph::FromSnapshot(dup_src).has_value());

  GraphSnapshot ok_src;
  ok_src.ontology_relation.emplace("r", RelationTypeSnapshot{"#0a1b2c", "solid", false, true});
  const Graph loaded = Graph::FromSnapshot(ok_src).value();
  EXPECT_EQ(loaded.ToSnapshot().ontology_relation.at("r").color, "#0A1B2C");
}

TEST(GraphValidation, InvalidEnumValuesRejectedAtAddType) {
  Graph g;
  const Graph before = g;
  EXPECT_THROW(g.AddNodeType("bad", "#112233", static_cast<ravel::Shape>(255), "#445566"),
               ravel::DomainError);
  EXPECT_THROW(g.AddRelationType("bad", "#112233", static_cast<ravel::Arrow>(255), false, true),
               ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));
}

TEST(GraphValidation, ResolveNodeReturnsConfiguredType) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rounded_rect, "#445566");

  const NodeType& type = g.ResolveNode("nt");
  EXPECT_EQ(type.color, "#112233");
  EXPECT_EQ(type.shape, ravel::Shape::rounded_rect);
  EXPECT_EQ(type.frame_color, "#445566");
}

TEST(GraphValidation, ResolveRelationReturnsConfiguredType) {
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
  const Graph before = g;
  EXPECT_THROW((void)g.ResolveNode("unknown"), ravel::DomainError);
  EXPECT_THROW((void)g.ResolveRelation("unknown"), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));
}

TEST(GraphValidation, InvalidRelationTypeDefinitionsThrow) {
  Graph g;
  const Graph before = g;
  EXPECT_THROW(g.AddRelationType("rt", "invalid", ravel::Arrow::solid, false, true),
               ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));
}

TEST(GraphFromSnapshot, InvalidRelationTypeDefinitionsRejected) {
  GraphSnapshot src;
  src.ontology_relation.emplace("rt", RelationTypeSnapshot{"invalid", "solid", false, true});
  EXPECT_FALSE(Graph::FromSnapshot(src).has_value());

  src.ontology_relation["rt"] = RelationTypeSnapshot{"#112233", "invalid", false, true};
  EXPECT_FALSE(Graph::FromSnapshot(src).has_value());
}

TEST(GraphValidation, InvalidNodeTypeDefinitionsThrow) {
  Graph g;
  const Graph before = g;
  EXPECT_THROW(g.AddNodeType("nt", "invalid", ravel::Shape::rect, "#445566"), ravel::DomainError);
  EXPECT_THROW(g.AddNodeType("nt", "#112233", ravel::Shape::rect, "invalid"), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));
}

TEST(GraphValidation, InvalidColorsThrowWithoutChangingOntology) {
  Graph g;
  const Graph before = g;
  const char* invalid_colors[] = {
      "112233", "#11223", "#11223/", "#11223:", "#11223G", "#11223`", "#11223g", "#11223{"};

  for (const char* color : invalid_colors) {
    EXPECT_THROW(g.AddNodeType("nt", color, ravel::Shape::rect, "#445566"), ravel::DomainError);
    EXPECT_TRUE(g.SessionEqual(before));
    EXPECT_THROW(g.AddNodeType("nt", "#112233", ravel::Shape::rect, color), ravel::DomainError);
    EXPECT_TRUE(g.SessionEqual(before));
    EXPECT_THROW(g.AddRelationType("rt", color, ravel::Arrow::solid, false, true),
                 ravel::DomainError);
    EXPECT_TRUE(g.SessionEqual(before));
  }
}

TEST(Types, StringConversionRejectsUnknownEnumValues) {
  EXPECT_THROW((void)ravel::ToString(static_cast<ravel::Shape>(255)), std::logic_error);
  EXPECT_THROW((void)ravel::ToString(static_cast<ravel::Arrow>(255)), std::logic_error);
}

TEST(GraphFromSnapshot, InvalidNodeTypeDefinitionsRejected) {
  GraphSnapshot src;
  src.ontology_node.emplace("nt", ravel::NodeTypeSnapshot{"invalid", "rect", "#445566"});
  EXPECT_FALSE(Graph::FromSnapshot(src).has_value());

  src.ontology_node["nt"] = ravel::NodeTypeSnapshot{"#112233", "rect", "invalid"};
  EXPECT_FALSE(Graph::FromSnapshot(src).has_value());

  src.ontology_node["nt"] = ravel::NodeTypeSnapshot{"#112233", "invalid", "#445566"};
  EXPECT_FALSE(Graph::FromSnapshot(src).has_value());
}

TEST(GraphFromSnapshot, CombinesOntologyAndEntityErrorsRootFirst) {
  GraphSnapshot src;
  src.ontology_node.emplace("nt", ravel::NodeTypeSnapshot{"#112233", "rect", "#445566"});
  src.ontology_node.emplace("bad_color", ravel::NodeTypeSnapshot{"red", "rect", "#445566"});
  src.nodes.emplace_back(10, "UsesBrokenType", "bad_color");
  src.nodes.emplace_back(11, "BadSize", "nt");
  src.nodes.back().size = -1.0;

  const auto res = Graph::FromSnapshot(src);
  ASSERT_FALSE(res.has_value());
  // 1 ontology InvalidColor + UnknownType for node 10 (skipped type) + InvalidSize for node 11.
  ASSERT_EQ(res.error().ontology.size(), 1u);
  EXPECT_EQ(res.error().ontology[0].code, ravel::OntologyErrorCode::InvalidColor);
  ASSERT_EQ(res.error().insert.size(), 2u);
  EXPECT_EQ(res.error().insert[0].code, ravel::InsertErrorCode::UnknownType);
  EXPECT_EQ(res.error().insert[1].code, ravel::InsertErrorCode::InvalidSize);
}

TEST(GraphFromSnapshot, VisuallyIdenticalOntologyTypesRejected) {
  GraphSnapshot nodes_src;
  nodes_src.ontology_node.emplace("a", ravel::NodeTypeSnapshot{"#112233", "rect", "#445566"});
  nodes_src.ontology_node.emplace("b", ravel::NodeTypeSnapshot{"#112233", "rect", "#445566"});
  EXPECT_FALSE(Graph::FromSnapshot(nodes_src).has_value());

  GraphSnapshot rel_src;
  rel_src.ontology_relation.emplace("r1",
                                    ravel::RelationTypeSnapshot{"#112233", "solid", true, false});
  // Same color/arrow/symmetric, differs only in transitive -> still visually identical.
  rel_src.ontology_relation.emplace("r2",
                                    ravel::RelationTypeSnapshot{"#112233", "solid", true, true});
  EXPECT_FALSE(Graph::FromSnapshot(rel_src).has_value());

  // Differing symmetric flag makes relation types visually distinct and loadable.
  rel_src.ontology_relation["r2"].symmetric = false;
  EXPECT_TRUE(Graph::FromSnapshot(rel_src).has_value());
}

TEST(GraphValidation, InvalidChangesLeaveEntitiesUnchanged) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, true);
  const auto id = g.AddNode("n", "nt");
  const auto rid = g.AddRelation(id, id, "rt");
  const Graph before = g;

  EXPECT_THROW((void)g.GetNode(42), ravel::DomainError);
  EXPECT_THROW((void)g.ChangeRelation(42, "rt", "description"), ravel::DomainError);
  EXPECT_THROW((void)g.ChangeNode(id, "n", "missing", "", 1), ravel::DomainError);
  EXPECT_THROW((void)g.ChangeNode(id, "n", "nt", "", 0), ravel::DomainError);
  EXPECT_THROW((void)g.ChangeNode(id, "n", "nt", "", std::numeric_limits<double>::infinity()),
               ravel::DomainError);
  EXPECT_THROW((void)g.ChangeRelation(rid, "missing", "description"), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));
}

TEST(GraphValidation, DirectChangesAndNoOpsCoverEveryField) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddNodeType("other_nt", "#112234", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, true);
  g.AddRelationType("other_rt", "#112234", ravel::Arrow::solid, false, true);
  const auto id = g.AddNode("n", "nt", "description", 2);
  const auto rid = g.AddRelation(id, id, "rt", "relation description");

  Node previous = g.ChangeNode(id, "renamed", "nt", "description", 2);
  EXPECT_EQ(previous.title, "n");
  EXPECT_EQ(g.ChangeNode(id, "renamed", "nt", "description", 2), g.GetNode(id));
  previous = g.ChangeNode(id, "renamed", "other_nt", "description", 2);
  EXPECT_EQ(previous.type, "nt");
  EXPECT_EQ(g.ChangeNode(id, "renamed", "other_nt", "description", 2), g.GetNode(id));
  previous = g.ChangeNode(id, "renamed", "other_nt", "changed", 2);
  EXPECT_EQ(previous.description, "description");
  EXPECT_EQ(g.ChangeNode(id, "renamed", "other_nt", "changed", 2), g.GetNode(id));
  previous = g.ChangeNode(id, "renamed", "other_nt", "changed", 3);
  EXPECT_EQ(previous.size, 2);
  EXPECT_EQ(g.ChangeNode(id, "renamed", "other_nt", "changed", 3), g.GetNode(id));

  Relation previous_relation = g.ChangeRelation(rid, "other_rt", "relation description");
  EXPECT_EQ(previous_relation.type, "rt");
  EXPECT_EQ(g.ChangeRelation(rid, "other_rt", "relation description"), g.GetRelation(rid));
  previous_relation = g.ChangeRelation(rid, "other_rt", "changed");
  EXPECT_EQ(previous_relation.description, "relation description");
  EXPECT_EQ(g.ChangeRelation(rid, "other_rt", "changed"), g.GetRelation(rid));
}

TEST(GraphFromSnapshot, EntityIdAtLimitRejectedWithoutAllocation) {
  {
    auto src = SnapshotWithTypes();
    src.nodes.emplace_back(kMaxEntities, "n", "nt");
    ExpectSnapshotError(src, "id=1000000 exceeds limit 1000000");
  }
  {
    auto src = SnapshotWithTypes();
    src.nodes.emplace_back(0, "n", "nt");
    src.relations.emplace_back(kMaxEntities, 0, 0, "rt");
    ExpectSnapshotError(src, "id=1000000 exceeds limit 1000000");
  }
}

TEST(GraphFromSnapshot, DuplicateEdgeTupleRejectedViaInsert) {
  // InsertRelation отклоняет дубль (from, to, type) — FromSnapshot наследует проверку.
  auto src = SnapshotWithTypes();
  src.nodes.emplace_back(0, "a", "nt");
  src.nodes.emplace_back(1, "b", "nt");
  src.relations.emplace_back(0, 0, 1, "rt");
  src.relations.emplace_back(1, 0, 1, "rt");
  EXPECT_FALSE(Graph::FromSnapshot(src).has_value());
}

TEST(GraphRelationUniqueness, ChangeRelationRejectsDuplicateAndAllowsSelf) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, false);
  g.AddRelationType("rt2", "#445566", ravel::Arrow::solid, false, false);
  const NodeId a = g.AddNode("a", "nt");
  const NodeId b = g.AddNode("b", "nt");
  const RelationId r1 = g.AddRelation(a, b, "rt", "first");
  g.AddRelation(a, b, "rt2");

  const Graph before = g;
  EXPECT_THROW((void)g.ChangeRelation(r1, "rt2", "x"), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));

  // Same type and description-only edits must not match the relation itself in access_.
  const Relation prev = g.ChangeRelation(r1, "rt", "updated");
  EXPECT_EQ(prev.description, "first");
  EXPECT_EQ(g.GetRelation(r1).type, "rt");
  EXPECT_EQ(g.GetRelation(r1).description, "updated");
  (void)g.ChangeRelation(r1, "rt", "updated");
}

TEST(GraphRelationUniqueness, RestoreBatchAfterCascadeDeleteRoundTrips) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, false);
  const NodeId a = g.AddNode("a", "nt");
  const NodeId b = g.AddNode("b", "nt");
  g.AddRelation(a, b, "rt");
  g.AddRelation(b, a, "rt");
  const Graph before = g;

  const auto deleted = g.Delete({a}, {});
  g.Restore({a}, deleted);
  EXPECT_TRUE(g.SessionEqual(before));
}

TEST(GraphSymmetricUniqueness, AddRejectsMirrorButKeepsLoopAndPlainReverse) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("sym", "#112233", ravel::Arrow::solid, true, false);
  g.AddRelationType("plain", "#445566", ravel::Arrow::solid, false, false);
  const NodeId a = g.AddNode("a", "nt");
  const NodeId b = g.AddNode("b", "nt");

  const RelationId ab = g.AddRelation(a, b, "sym");
  EXPECT_EQ(g.ResolveRelationId(b, a, "sym"), ab);  // зеркальный запрос находит ту же связь

  const Graph before = g;
  EXPECT_THROW(g.AddRelation(b, a, "sym"), ravel::DomainError);
  EXPECT_THROW(g.AddRelation(a, b, "sym"), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));

  // Петля и зеркальные рёбра несимметричного типа остаются допустимыми.
  g.AddRelation(a, a, "sym");
  g.AddRelation(a, b, "plain");
  g.AddRelation(b, a, "plain");

  // Round-trip снимка также сохраняет запрет на зеркальные дубли через FromSnapshot.
  EXPECT_TRUE(Graph::FromSnapshot(g.ToSnapshot()).has_value());
}

TEST(GraphSymmetricUniqueness, ChangeRejectsMirrorAndCrossTypeMirror) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("sym", "#112233", ravel::Arrow::solid, true, false);
  g.AddRelationType("sym2", "#445566", ravel::Arrow::dashed, true, false);
  const NodeId a = g.AddNode("a", "nt");
  const NodeId b = g.AddNode("b", "nt");
  const NodeId c = g.AddNode("c", "nt");

  // Конвертация в symmetric при живой зеркальной дуге того же типа запрещена (для симметричных
  // и прямой порядок запрещён — пара b->a и a->b одного типа невозможна ни через Add, ни через
  // Change).
  const RelationId ba = g.AddRelation(b, a, "sym");
  const RelationId ab2 = g.AddRelation(a, b, "sym2");
  const Graph before = g;
  EXPECT_THROW((void)g.ChangeRelation(ab2, "sym", ""), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));

  // Смена description у симметричного ребра само с собой не конфликтует.
  (void)g.ChangeRelation(ba, "sym", "renamed");

  // Живую несимметричную дугу a->c можно сменить на symmetric (зеркала нет), а вот смену
  // plain-дуги c->b на sym при живом b->c типа sym — нельзя, состояние не меняется.
  g.AddRelationType("plain", "#778899", ravel::Arrow::solid, false, false);
  (void)g.ChangeRelation(g.AddRelation(a, c, "plain"), "sym", "");
  g.AddRelation(b, c, "sym");
  const RelationId cb_plain = g.AddRelation(c, b, "plain");
  const Graph before_mirror_change = g;
  EXPECT_THROW((void)g.ChangeRelation(cb_plain, "sym", ""), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before_mirror_change));
}

TEST(GraphSymmetricUniqueness, RestoreRejectsMirrorAgainstLiveAndWithinBatch) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("sym", "#112233", ravel::Arrow::solid, true, false);
  const NodeId a = g.AddNode("a", "nt");
  const NodeId b = g.AddNode("b", "nt");

  // Случай 1: восстановление дуги при живом зеркале другого id конфликтует с живым зеркалом.
  const RelationId ab = g.AddRelation(a, b, "sym");
  g.DeleteRelations({ab});
  const RelationId ba = g.AddRelation(b, a, "sym");
  const Graph before = g;
  EXPECT_THROW(g.RestoreRelations({ab}), ravel::DomainError);
  EXPECT_TRUE(g.SessionEqual(before));
  g.DeleteRelations({ba});
  EXPECT_NO_THROW(g.RestoreRelations({ab}));

  // Случай 2: пакет Restore содержит взаимно зеркальные пары (b->a и a->b), ни одна не жива.
  g.DeleteRelations({ab});
  const RelationId ba_new = g.AddRelation(b, a, "sym");
  g.DeleteRelations({ba_new});
  EXPECT_THROW(g.RestoreRelations({ab, ba_new}), ravel::DomainError);
  EXPECT_FALSE(g.HasRelation(ab));
  EXPECT_FALSE(g.HasRelation(ba_new));
  // Пакет из одной из них по-прежнему валиден (сильная гарантия: до этого ничего не применилось).
  EXPECT_NO_THROW(g.RestoreRelations({ba_new}));
}

TEST(GraphAddNode, TailDeleteDoesNotReuseSlotWithinSession) {
  Graph g;
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  EXPECT_EQ(g.AddNode("first", "model"), 0);
  EXPECT_EQ(g.AddNode("second", "model"), 1);
  g.DeleteNodes({1});
  EXPECT_EQ(g.AddNode("third", "model"), 2);
  EXPECT_EQ(g.NodeSlotCount(), 3);
}

TEST(GraphAdd, FailedAddLeavesSlotsAndStateUnchanged) {
  Graph g;
  g.AddNodeType("model", "#4a90d9", ravel::Shape::rect, "#000000");
  g.AddRelationType("is_a", "#000000", ravel::Arrow::solid, false, true);
  const NodeId a = g.AddNode("A", "model");
  const NodeId b = g.AddNode("B", "model");
  const RelationId r = g.AddRelation(a, b, "is_a");
  const Graph before = g;

  EXPECT_THROW(g.AddNode("bad", "model", "", -1.0), ravel::DomainError);
  EXPECT_THROW(g.AddNode("bad", "unknown"), ravel::DomainError);
  EXPECT_THROW(g.AddRelation(a, b, "is_a"), ravel::DomainError);    // дубликат
  EXPECT_THROW(g.AddRelation(a, 999, "is_a"), ravel::DomainError);  // мёртвый конец
  EXPECT_TRUE(g.SessionEqual(before));
  EXPECT_EQ(g.NodeSlotCount(), 2);
  EXPECT_EQ(g.RelationSlotCount(), 1);

  // Отклонённая вставка не зарезервировала id и не оставила мёртвых плейсхолдеров.
  EXPECT_EQ(g.AddNode("C", "model"), 2);
  EXPECT_EQ(g.AddRelation(b, a, "is_a"), r + 1);
}

TEST(GraphSessionEqual, TreatsEmptyAndAbsentAccessEntriesAsEquivalent) {
  Graph a;
  a.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  a.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, false);
  const NodeId n0 = a.AddNode("A", "nt");
  const NodeId n1 = a.AddNode("B", "nt");
  const RelationId r0 = a.AddRelation(n0, n1, "rt");
  a.DeleteRelations({r0});  // access_[n0] остаётся записью с пустым вектором

  Graph b;
  b.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  b.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, false);
  b.AddNode("A", "nt");
  b.AddNode("B", "nt");
  b.AddRelation(n0, n1, "rt");
  b.DeleteNodes({n0});   // стирает ключ n0 из access_ и каскадно уводит r0 в Restorable
  b.RestoreNodes({n0});  // воскрешает только узел, запись в access_ не пересоздаётся

  const GraphSnapshot sa = a.ToSnapshot();
  const GraphSnapshot sb = b.ToSnapshot();
  EXPECT_TRUE(sa.nodes == sb.nodes && sa.relations == sb.relations &&
              sa.ontology_node == sb.ontology_node && sa.ontology_relation == sb.ontology_relation);
  EXPECT_TRUE(a.SessionEqual(b));
  EXPECT_TRUE(b.SessionEqual(a));

  b.MoveNode(n0, {5.0, 5.0});
  EXPECT_FALSE(a.SessionEqual(b));
}

TEST(GraphSessionEqual, DetectsPubliclyReachableStateDifferences) {
  Graph base;
  base.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  base.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, true);
  const NodeId a = base.AddNode("A", "nt");
  const NodeId b = base.AddNode("B", "nt");
  const RelationId r = base.AddRelation(a, b, "rt");
  base.MoveNode(a, {10.0, 20.0});
  EXPECT_TRUE(base.SessionEqual(base));

  {
    Graph other = base;
    other.AddNode("C", "nt");
    EXPECT_FALSE(base.SessionEqual(other));
  }
  {
    Graph other = base;
    other.ChangeNode(a, "changed", "nt", "", 1.0);
    EXPECT_FALSE(base.SessionEqual(other));
  }
  {
    Graph other = base;
    other.ChangeRelation(r, "rt", "changed");
    EXPECT_FALSE(base.SessionEqual(other));
  }
  {
    Graph other = base;
    other.MoveNode(a, {30.0, 40.0});
    EXPECT_FALSE(base.SessionEqual(other));
  }
  {
    Graph other = base;
    other.AddNodeType("nt2", "#112234", ravel::Shape::rect, "#445566");
    EXPECT_FALSE(base.SessionEqual(other));
  }
  {
    Graph other = base;
    other.DeleteRelations({r});
    EXPECT_FALSE(base.SessionEqual(other));
  }
  {
    Graph other = base;
    other.DeleteNodes({a});
    EXPECT_FALSE(base.SessionEqual(other));
  }
  {
    const Graph empty;
    EXPECT_FALSE(base.SessionEqual(empty));
    EXPECT_FALSE(empty.SessionEqual(base));
  }
}

TEST(GraphForEachLive, EarlyStopAndExhaustionSkipDeletedSlots) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, true);
  const NodeId n0 = g.AddNode("n0", "nt");
  const NodeId n1 = g.AddNode("n1", "nt");
  const NodeId n2 = g.AddNode("n2", "nt");
  const RelationId r0 = g.AddRelation(n0, n2, "rt");
  const RelationId r1 = g.AddRelation(n0, n0, "rt");
  const RelationId r2 = g.AddRelation(n2, n0, "rt");
  g.DeleteNodes({n1});
  g.DeleteRelations({r0});

  int calls = 0;
  int stop_after = 1;
  std::vector<NodeId> visited_nodes;
  auto node_fn = [&](NodeId id, const Node&) {
    ++calls;
    visited_nodes.push_back(id);
    return calls != stop_after;
  };
  g.ForEachLiveNode(node_fn);
  EXPECT_EQ(visited_nodes, std::vector<NodeId>{n0});

  calls = 0;
  stop_after = 100;
  visited_nodes.clear();
  g.ForEachLiveNode(node_fn);
  EXPECT_EQ(visited_nodes, (std::vector<NodeId>{n0, n2}));

  calls = 0;
  stop_after = 1;
  std::vector<RelationId> visited_relations;
  auto rel_fn = [&](RelationId id, const Relation&) {
    ++calls;
    visited_relations.push_back(id);
    return calls != stop_after;
  };
  g.ForEachLiveRelation(rel_fn);
  EXPECT_EQ(visited_relations, std::vector<RelationId>{r1});

  calls = 0;
  stop_after = 100;
  visited_relations.clear();
  g.ForEachLiveRelation(rel_fn);
  EXPECT_EQ(visited_relations, (std::vector<RelationId>{r1, r2}));
}

TEST(GraphChangeFields, LongStringsAndSingleFieldChanges) {
  Graph g;
  const std::string nt1(40, 'a');
  const std::string nt2(40, 'b');
  const std::string rt1(40, 'c');
  const std::string rt2(40, 'd');
  const std::string title(50, 't');
  const std::string alt_title(50, 'u');
  const std::string desc(60, 'x');
  const std::string alt_desc(60, 'y');
  g.AddNodeType(nt1, "#112233", ravel::Shape::rect, "#445566");
  g.AddNodeType(nt2, "#556677", ravel::Shape::oval, "#8899aa");
  g.AddRelationType(rt1, "#112233", ravel::Arrow::solid, false, true);
  g.AddRelationType(rt2, "#556677", ravel::Arrow::dashed, false, true);
  const NodeId n0 = g.AddNode(title, nt1, desc, 2.0);
  const NodeId n1 = g.AddNode("other", nt1, "", 1.0);
  const RelationId r0 = g.AddRelation(n0, n1, rt1, desc);

  EXPECT_EQ(g.ChangeNode(n0, title, nt1, desc, 2.0).title, title);
  (void)g.ChangeNode(n0, alt_title, nt1, desc, 2.0);
  EXPECT_EQ(g.GetNode(n0).title, alt_title);
  (void)g.ChangeNode(n0, alt_title, nt2, desc, 2.0);
  EXPECT_EQ(g.GetNode(n0).type, nt2);
  (void)g.ChangeNode(n0, alt_title, nt2, alt_desc, 2.0);
  EXPECT_EQ(g.GetNode(n0).description, alt_desc);
  (void)g.ChangeNode(n0, alt_title, nt2, alt_desc, 4.0);
  EXPECT_EQ(g.GetNode(n0).size, 4.0);
  (void)g.ChangeNode(n0, title, nt1, desc, 2.0);
  EXPECT_EQ(g.GetNode(n0), Node(title, nt1, desc, 2.0));

  EXPECT_EQ(g.ChangeRelation(r0, rt1, desc).type, rt1);
  (void)g.ChangeRelation(r0, rt1, alt_desc);
  EXPECT_EQ(g.GetRelation(r0).description, alt_desc);
  (void)g.ChangeRelation(r0, rt2, alt_desc);
  EXPECT_EQ(g.GetRelation(r0).type, rt2);
  (void)g.ChangeRelation(r0, rt1, desc);
  EXPECT_EQ(g.GetRelation(r0), Relation(n0, n1, rt1, desc));
}

TEST(CoreDtoEquality, FieldByFieldComparisonsCoverShortCircuitBranches) {
  const ravel::Position pos{1.0, 2.0};
  EXPECT_TRUE(pos == pos);
  EXPECT_FALSE((pos == ravel::Position{3.0, 2.0}));
  EXPECT_FALSE((pos == ravel::Position{1.0, 3.0}));

  ravel::NodeSnapshot ns{3, "title", "nt", "desc", 2.5, pos};
  EXPECT_TRUE(ns == ns);
  for (int field = 0; field < 6; ++field) {
    auto other = ns;
    switch (field) {
      case 0:
        other.id = 4;
        break;
      case 1:
        other.title = "other";
        break;
      case 2:
        other.type = "other";
        break;
      case 3:
        other.description = "other";
        break;
      case 4:
        other.size = 9.0;
        break;
      case 5:
        other.position.x = 9.0;
        break;
    }
    EXPECT_FALSE(ns == other) << "NodeSnapshot field " << field;
  }

  ravel::RelationSnapshot rs{5, 3, 2, "rt", "desc"};
  EXPECT_TRUE(rs == rs);
  for (int field = 0; field < 5; ++field) {
    auto other = rs;
    switch (field) {
      case 0:
        other.id = 6;
        break;
      case 1:
        other.from = 7;
        break;
      case 2:
        other.to = 8;
        break;
      case 3:
        other.type = "other";
        break;
      case 4:
        other.description = "other";
        break;
    }
    EXPECT_FALSE(rs == other) << "RelationSnapshot field " << field;
  }

  const ravel::NodeTypeSnapshot nts{"#112233", "rect", "#445566"};
  EXPECT_TRUE(nts == nts);
  EXPECT_FALSE((nts == ravel::NodeTypeSnapshot{"#112234", "rect", "#445566"}));
  EXPECT_FALSE((nts == ravel::NodeTypeSnapshot{"#112233", "oval", "#445566"}));
  EXPECT_FALSE((nts == ravel::NodeTypeSnapshot{"#112233", "rect", "#445567"}));

  const ravel::RelationTypeSnapshot rts{"#112233", "solid", false, true};
  EXPECT_TRUE(rts == rts);
  EXPECT_FALSE((rts == ravel::RelationTypeSnapshot{"#112234", "solid", false, true}));
  EXPECT_FALSE((rts == ravel::RelationTypeSnapshot{"#112233", "dashed", false, true}));
  EXPECT_FALSE((rts == ravel::RelationTypeSnapshot{"#112233", "solid", true, true}));
  EXPECT_FALSE((rts == ravel::RelationTypeSnapshot{"#112233", "solid", false, false}));

  const ravel::GraphSnapshot gs{{{"nt", nts}}, {{"rt", rts}}, {ns}, {rs}};
  EXPECT_TRUE(gs == gs);
  {
    auto other = gs;
    other.ontology_node.clear();
    EXPECT_FALSE(gs == other);
  }
  {
    auto other = gs;
    other.ontology_relation.clear();
    EXPECT_FALSE(gs == other);
  }
  {
    auto other = gs;
    other.nodes.clear();
    EXPECT_FALSE(gs == other);
  }
  {
    auto other = gs;
    other.relations.clear();
    EXPECT_FALSE(gs == other);
  }

  const Node node("title", "nt", "desc", 2.5);
  EXPECT_TRUE(node == node);
  EXPECT_FALSE(node == Node("other", "nt", "desc", 2.5));
  EXPECT_FALSE(node == Node("title", "other", "desc", 2.5));
  EXPECT_FALSE(node == Node("title", "nt", "other", 2.5));
  EXPECT_FALSE(node == Node("title", "nt", "desc", 9.0));

  const Relation rel(3, 2, "rt", "desc");
  EXPECT_TRUE(rel == rel);
  EXPECT_FALSE(rel == Relation(7, 2, "rt", "desc"));
  EXPECT_FALSE(rel == Relation(3, 8, "rt", "desc"));
  EXPECT_FALSE(rel == Relation(3, 2, "other", "desc"));
  EXPECT_FALSE(rel == Relation(3, 2, "rt", "other"));

  const ravel::NodeType nt{"#112233", ravel::Shape::rect, "#445566"};
  EXPECT_TRUE(nt == nt);
  EXPECT_FALSE((nt == ravel::NodeType{"#112234", ravel::Shape::rect, "#445566"}));
  EXPECT_FALSE((nt == ravel::NodeType{"#112233", ravel::Shape::oval, "#445566"}));
  EXPECT_FALSE((nt == ravel::NodeType{"#112233", ravel::Shape::rect, "#445567"}));

  const ravel::RelationType rt{"#112233", ravel::Arrow::solid, false, true};
  EXPECT_TRUE(rt == rt);
  EXPECT_FALSE((rt == ravel::RelationType{"#112234", ravel::Arrow::solid, false, true}));
  EXPECT_FALSE((rt == ravel::RelationType{"#112233", ravel::Arrow::dashed, false, true}));
  EXPECT_FALSE((rt == ravel::RelationType{"#112233", ravel::Arrow::solid, true, true}));
  EXPECT_FALSE((rt == ravel::RelationType{"#112233", ravel::Arrow::solid, false, false}));

  ravel::Ontology ont_a, ont_b;
  ont_a.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  ont_a.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, true);
  ont_b = ont_a;
  EXPECT_TRUE(ont_a == ont_b);
  ont_b.AddNodeType("nt2", "#556677", ravel::Shape::oval, "#8899aa");
  EXPECT_FALSE(ont_a == ont_b);
  ravel::Ontology ont_c = ont_a;
  ont_c.AddRelationType("rt2", "#556677", ravel::Arrow::dashed, false, false);
  EXPECT_FALSE(ont_a == ont_c);

  ravel::Graph cycle_g;
  cycle_g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  cycle_g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, false);
  cycle_g.AddNode("A", "nt");
  cycle_g.AddNode("B", "nt");
  cycle_g.AddNode("C", "nt");
  cycle_g.AddRelation(0, 1, "rt");
  cycle_g.AddRelation(1, 2, "rt");
  cycle_g.AddRelation(2, 0, "rt");
  cycle_g.AddRelation(0, 0, "rt");  // id 3: self-loop

  ravel::AllowedCycles ac_a, ac_b;
  EXPECT_TRUE(ac_a == ac_b);
  ac_a.Add(cycle_g, {0, 1, 2});
  EXPECT_FALSE(ac_a == ac_b);
  ac_b = ac_a;
  EXPECT_TRUE(ac_a == ac_b);
  ac_b.Add(cycle_g, {3});
  EXPECT_FALSE(ac_a == ac_b);
}

TEST(OntologyValidation, OutOfRangeEnumValuesAndMultiErrorJoin) {
  ravel::Ontology ont;
  ont.AddNodeType("ok_nt", "#112233", ravel::Shape::rect, "#445566");
  ont.AddRelationType("ok_rt", "#112233", ravel::Arrow::solid, false, false);

  // Out-of-range Shape/Arrow reach ToString inside Insert*Type, whose logic_error catch
  // builds InvalidShape/InvalidArrow; invalid colors add sibling errors so
  // FormatOntologyErrors joins them with "; " and skips the visual-twin lookup.
  try {
    ont.AddNodeType("bad_shape", "red", static_cast<ravel::Shape>(999), "blue");
    FAIL() << "expected DomainError for out-of-range shape";
  } catch (const ravel::DomainError& e) {
    const std::string msg = e.what();
    EXPECT_NE(msg.find("invalid shape value "), std::string::npos) << msg;
    EXPECT_NE(msg.find("invalid color"), std::string::npos) << msg;
    EXPECT_NE(msg.find("; "), std::string::npos) << msg;
  }
  EXPECT_FALSE(ont.HasNodeType("bad_shape"));

  try {
    ont.AddRelationType("bad_arrow", "red", static_cast<ravel::Arrow>(999), false, false);
    FAIL() << "expected DomainError for out-of-range arrow";
  } catch (const ravel::DomainError& e) {
    const std::string msg = e.what();
    EXPECT_NE(msg.find("invalid arrow value "), std::string::npos) << msg;
    EXPECT_NE(msg.find("invalid color"), std::string::npos) << msg;
    EXPECT_NE(msg.find("; "), std::string::npos) << msg;
  }
  EXPECT_FALSE(ont.HasRelationType("bad_arrow"));

  // Single-error DomainErrors and separate boolean combinations of (color_ok, frame_ok)
  // against a non-empty shape/arrow name.
  EXPECT_THROW(ont.AddNodeType("bad_c", "red", ravel::Shape::oval, "#445566"), ravel::DomainError);
  EXPECT_THROW(ont.AddNodeType("bad_f", "#112233", ravel::Shape::oval, "red"), ravel::DomainError);
  EXPECT_THROW(ont.AddRelationType("bad_rc", "red", ravel::Arrow::dashed, false, false),
               ravel::DomainError);
  EXPECT_FALSE(ont.HasNodeType("bad_c"));
  EXPECT_FALSE(ont.HasNodeType("bad_f"));
  EXPECT_FALSE(ont.HasRelationType("bad_rc"));
  EXPECT_EQ(ont.ontology_node().size(), 1u);
  EXPECT_EQ(ont.ontology_relation().size(), 1u);
}

TEST(GraphValidation, MultiErrorInsertFormatsContextsAndLeavesStateUnchanged) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, false);
  g.AddNode("n0", "nt");
  g.AddNode("n1", "nt");
  g.AddRelation(0, 1, "rt");
  const Graph before = g;

  const double kNaN = std::numeric_limits<double>::quiet_NaN();
  const double kInf = std::numeric_limits<double>::infinity();

  try {
    g.AddNode("t", "missing_type", "", -2.0, {kNaN, kInf});
    FAIL() << "expected DomainError for multi-invalid AddNode";
  } catch (const ravel::DomainError& e) {
    const std::string msg = e.what();
    EXPECT_NE(msg.find("unknown type"), std::string::npos) << msg;
    EXPECT_NE(msg.find("invalid size"), std::string::npos) << msg;
    EXPECT_NE(msg.find("non-finite position"), std::string::npos) << msg;
    EXPECT_NE(msg.find("; "), std::string::npos) << msg;
  }
  EXPECT_TRUE(g.SessionEqual(before));

  try {
    g.AddRelation(99, 98, "missing_rel", "");
    FAIL() << "expected DomainError for multi-invalid AddRelation";
  } catch (const ravel::DomainError& e) {
    const std::string msg = e.what();
    EXPECT_NE(msg.find("unknown type"), std::string::npos) << msg;
    EXPECT_NE(msg.find("dead endpoint"), std::string::npos) << msg;
    EXPECT_NE(msg.find("; "), std::string::npos) << msg;
  }
  EXPECT_TRUE(g.SessionEqual(before));

  EXPECT_EQ(g.NodeSlotCount(), 2u);
  EXPECT_EQ(g.RelationSlotCount(), 1u);
}

TEST(GraphSnapshot, ToSnapshotSkipsTrailingNonAliveSlots) {
  Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, false);
  for (int i = 0; i < 3; ++i) {
    g.AddNode("n", "nt");
  }
  for (NodeId to = 1; to <= 2; ++to) {
    g.AddRelation(0, to, "rt");
  }
  g.DeleteRelations({1});
  g.DeleteNodes({2});

  const GraphSnapshot snap = g.ToSnapshot();
  EXPECT_EQ(snap.nodes.size(), 2u);
  EXPECT_EQ(snap.relations.size(), 1u);
}
