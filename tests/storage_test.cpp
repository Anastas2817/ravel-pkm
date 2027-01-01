#ifdef _MSC_VER
#pragma warning(disable : 26495 26439)
#endif

#include "storage.hpp"

#include "graph.hpp"

#include <algorithm>
#include <map>
#include <sstream>

#include <gtest/gtest.h>

using ravel::Graph;
using ravel::GraphSnapshot;
using ravel::Node;
using ravel::NodeId;
using ravel::NodeType;
using ravel::Relation;
using ravel::RelationId;
using ravel::RelationTypeSnapshot;
using ravel::storage::JsonStorage;
using ravel::storage::StorageErrorCode;

TEST(StorageLoadSave, RoundTrip) {
  GraphSnapshot src;
  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#002030", "rect", "#a0500b"));
  src.ontology_relation.emplace("reduce_to",
                                RelationTypeSnapshot("#003d00", "dashed", false, true));

  src.nodes.push_back(ravel::NodeSnapshot(1, "Уравнения с разделяющимися переменными", "model",
                                          "f(x)dx=g(y)dy", 2));
  src.nodes.push_back(ravel::NodeSnapshot(2, "Уравнения, сводящиеся к однородным", "model"));
  src.nodes.push_back(ravel::NodeSnapshot(3, "Уравнения Бернулли", "model"));
  src.nodes.push_back(ravel::NodeSnapshot(4, "Однородные уравнения", "model"));

  src.relations.push_back(ravel::RelationSnapshot(1, 2, 4, "reduce_to"));
  src.relations.push_back(ravel::RelationSnapshot(1, 3, 4, "reduce_to"));
  src.relations.push_back(ravel::RelationSnapshot(1, 4, 1, "reduce_to"));

  std::stringstream saved;
  (void)JsonStorage::Save({src, {}}, saved);
  GraphSnapshot dest = JsonStorage::Load(saved)->snapshot;

  EXPECT_EQ(src.ontology_node, dest.ontology_node);
  EXPECT_EQ(src.ontology_relation, dest.ontology_relation);

  EXPECT_EQ(src.nodes, dest.nodes);
  EXPECT_EQ(src.relations, dest.relations);
}

TEST(StorageLoadSave, ValidEmpty) {
  GraphSnapshot src;
  std::stringstream saved;
  (void)JsonStorage::Save({src, {}}, saved);
  GraphSnapshot dest = JsonStorage::Load(saved)->snapshot;

  EXPECT_TRUE(dest.nodes.empty());
  EXPECT_TRUE(dest.relations.empty());
}

TEST(StorageLoadSave, SurvivalOfLoners) {
  GraphSnapshot src;
  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#002030", "rect", "#a0500b"));
  src.ontology_relation.emplace("reduce_to",
                                RelationTypeSnapshot("#003d00", "dashed", false, true));
  src.nodes.push_back(ravel::NodeSnapshot(1, "Уравнения с разделяющимися переменными", "model",
                                          "f(x)dx=g(y)dy", 2));
  src.nodes.push_back(ravel::NodeSnapshot(2, "Уравнения, сводящиеся к однородным", "model"));
  src.nodes.push_back(ravel::NodeSnapshot(3, "Уравнения Бернулли", "model"));
  src.nodes.push_back(ravel::NodeSnapshot(4, "Однородные уравнения", "model"));

  src.relations.push_back(ravel::RelationSnapshot(1, 2, 4, "reduce_to"));
  src.relations.push_back(ravel::RelationSnapshot(1, 3, 4, "reduce_to"));
  src.relations.push_back(ravel::RelationSnapshot(1, 4, 1, "reduce_to"));

  src.nodes.push_back(ravel::NodeSnapshot(5, "Уравнение в полных дифференциалах", "model"));

  std::stringstream saved;
  (void)JsonStorage::Save({src, {}}, saved);
  GraphSnapshot dest = JsonStorage::Load(saved)->snapshot;

  EXPECT_EQ(src.ontology_node, dest.ontology_node);
  EXPECT_EQ(src.ontology_relation, dest.ontology_relation);

  EXPECT_EQ(src.nodes, dest.nodes);
  EXPECT_EQ(src.relations, dest.relations);
}

TEST(StorageLoad, WrongFormatVersion) {
  // Тест 1: format_version = 5 (не поддерживается)
  {
    std::stringstream ss{R"({
            "format_version": 5,
            "node_types": [],
            "relation_types": [],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 2: нет format_version
  {
    std::stringstream ss{R"({
            "node_types": [],
            "relation_types": [],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 3: format_version — строка вместо числа
  {
    std::stringstream ss{R"({
            "format_version": "3",
            "node_types": [],
            "relation_types": [],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
}

TEST(StorageLoad, AbsenceOfAnObject) {
  // Тест 3: нет node_types
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "relation_types" : [],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 4: нет relation_types
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "nodes" : [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 5: нет nodes
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "relations" : [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 6: нет relations
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [],
            "allowed_cycles" : []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 7: у узла нет position (секции positions в формате v4 больше нет)
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [{"name": "t", "color": "#000000", "shape": "rect", "frame_color": "#000000"}],
            "relation_types" : [],
            "nodes" : [{"id": 0, "title": "n", "type": "t"}],
            "relations": [],
            "allowed_cycles" : []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
}

TEST(StorageLoad, WrongTypeObject) {
  // Тест 3: int node_types
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : 7,
            "relation_types" : [],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 4: str relation_types
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : "wtf",
            "nodes" : [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 5: str nodes
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : "gg",
            "relations" : [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 6: int relations
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [],
            "relations" : 97097,
            "allowed_cycles" : []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 7: int allowed_cycles
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [],
            "relations" : [],
            "allowed_cycles" : 68626
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
}

TEST(StorageLoad, StrangeNodeType) {
  // Тест 1.1: имя отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [
              {"color": "#4a90d9", "shape": "rect",
              "frame_color": "#2c5f94"}
            ],
            "relation_types" : [],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 2.1: color отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [
              {"name": "#4a90d9", "shape": "rect",
              "frame_color": "#2c5f94"}
            ],
            "relation_types" : [],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 3.1: shape отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [
              {"name": "#4a90d9", "color": "rect",
              "frame_color": "#2c5f94"}
            ],
            "relation_types" : [],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 4.1: frame_color отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [
              {"name": "#4a90d9", "color": "rect",
              "shape": "#2c5f94"}
            ],
            "relation_types" : [],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 1.2: имя int
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [
              {"name": 67, "color": "#4a90d9", "shape": "rect",
              "frame_color": "#2c5f94"}
            ],
            "relation_types" : [],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 2.2: color array
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [
              {"name": "67", "color": [], "shape": "rect",
              "frame_color": "#2c5f94"}
            ],
            "relation_types" : [],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 3.2: shape array
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [
              {"name": "67", "color": "#000000", "shape": [],
              "frame_color": "#2c5f94"}
            ],
            "relation_types" : [],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 4.2: frame_color int
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [
              {"name": "67", "color": "#000000", "shape": "[]",
              "frame_color": 111119}
            ],
            "relation_types" : [],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
}

TEST(StorageLoad, UnknownNodeTypeShapeRemainsRaw) {
  std::stringstream ss{R"({
          "format_version": 4,
          "node_types": [
            {"name": "nt", "color": "#112233", "shape": "unknown",
            "frame_color": "#445566"}
          ],
          "relation_types": [],
          "nodes": [],
          "relations": [],
          "allowed_cycles": []
      })"};

  const GraphSnapshot snapshot = JsonStorage::Load(ss)->snapshot;
  EXPECT_EQ(snapshot.ontology_node.at("nt").shape, "unknown");
  EXPECT_FALSE(Graph::FromSnapshot(snapshot).has_value());
}

TEST(StorageLoad, UnknownRelationTypeArrowRemainsRaw) {
  std::stringstream ss{R"({
          "format_version": 4,
          "node_types": [],
          "relation_types": [
            {"name": "rt", "color": "#112233", "arrow": "unknown",
            "symmetric": false, "transitive": true}
          ],
          "nodes": [],
          "relations": [],
          "allowed_cycles": []
      })"};

  const GraphSnapshot snapshot = JsonStorage::Load(ss)->snapshot;
  EXPECT_EQ(snapshot.ontology_relation.at("rt").arrow, "unknown");
  EXPECT_FALSE(Graph::FromSnapshot(snapshot).has_value());
}

TEST(StorageLoad, StrangeRelationType) {
  // Тест 1.1: name отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [
              {"color": "#4a90d9", "arrow": "solid",
               "symmetric": false, "transitive": true}
            ],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 2.1: color отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [
              {"name": "is_a", "arrow": "solid",
               "symmetric": false, "transitive": true}
            ],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 3.1: arrow отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [
              {"name": "is_a", "color": "#4a90d9",
               "symmetric": false, "transitive": true}
            ],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 4.1: symmetric отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [
              {"name": "is_a", "color": "#4a90d9", "arrow": "solid",
               "transitive": true}
            ],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 5.1: transitive отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [
              {"name": "is_a", "color": "#4a90d9", "arrow": "solid",
               "symmetric": false}
            ],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 1.2: name array
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [
              {"name": [], "color": "#4a90d9", "arrow": "solid",
               "symmetric": false, "transitive": true}
            ],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 2.2: color int
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [
              {"name": "is_a", "color": 67, "arrow": "solid",
               "symmetric": false, "transitive": true}
            ],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 3.2: arrow array
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [
              {"name": "is_a", "color": "#4a90d9", "arrow": [],
               "symmetric": false, "transitive": true}
            ],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 4.2: symmetric str
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [
              {"name": "is_a", "color": "#4a90d9", "arrow": "solid",
               "symmetric": "false", "transitive": true}
            ],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 5.2: transitive int
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [
              {"name": "is_a", "color": "#4a90d9", "arrow": "solid",
               "symmetric": false, "transitive": 1}
            ],
            "nodes": [],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
}

TEST(StorageLoad, StrangeNode) {
  // Тест 1.1: id отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [
              {"title": "Степенная функция", "type": "function",
              "description": "f(x) = x^n"}
            ],
            "relations": [],
            "positions": [ null ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 2.1: title отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [
              {"id": 1, "type": "function",
              "description": "f(x) = x^n"}
            ],
            "relations": [],
            "positions": [ null ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 3.1: type отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [
              {"id": 1, "title": "Степенная функция",
              "description": "f(x) = x^n"}
            ],
            "relations": [],
            "positions": [ null ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 1.2: id str
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [
              {"id": "max", "title": "Степенная функция", "type": "function",
              "description": "f(x) = x^n"}
            ],
            "relations": [],
            "positions": [ null ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 2.2: title int
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [
              {"id": 1, "title": 56, "type": "function",
              "description": "f(x) = x^n"}
            ],
            "relations": [],
            "positions": [ null ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 3.2: type array
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [
              {"id": 1, "title": "Степенная функция", "type": [],
              "description": "f(x) = x^n"}
            ],
            "relations": [],
            "positions": [ null ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 4.2: description array
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [
              {"id": 1, "title": "Степенная функция", "type": "function",
              "description": []}
            ],
            "relations": [],
            "positions": [ null ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 5.2: size str
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [
              {"id": 1, "title": "Степенная функция", "type": "function",
              "description": "f(x) = x^n", "size": "big"}
            ],
            "relations": [],
            "positions": [ null ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
}

TEST(StorageLoad, StrangeRelation) {
  // Тест 1.1: id отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [],
            "relations" : [
              {"from": 1, "to": 3, "type": "is_defined_on",
               "description": "степенная функция с натуральным показателем задана на всей прямой"}
            ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 1.2: from отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [],
            "relations" : [
              {"id": 5, "to": 3, "type": "is_defined_on",
               "description": "степенная функция с натуральным показателем задана на всей прямой"}
            ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 3.1: to отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [],
            "relations" : [
              {"id": 5, "from": 1, "type": "is_defined_on",
               "description": "степенная функция с натуральным показателем задана на всей прямой"}
            ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 4.1: type отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [],
            "relations" : [
              {"id": 5, "from": 1, "to": 3,
               "description": "степенная функция с натуральным показателем задана на всей прямой"}
            ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 1.2: id array
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [],
            "relations" : [
              {"id": [], "from": 1, "to": 3, "type": "is_defined_on",
               "description": "степенная функция с натуральным показателем задана на всей прямой"}
            ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 2.2: from str
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [],
            "relations" : [
              {"id": 5, "from": "функция", "to": 3, "type": "is_defined_on",
               "description": "степенная функция с натуральным показателем задана на всей прямой"}
            ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 3.2: to str
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [],
            "relations" : [
              {"id": 5, "from": 1, "to": "3", "type": "is_defined_on",
               "description": "степенная функция с натуральным показателем задана на всей прямой"}
            ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 4.2: type int
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [],
            "relations" : [
              {"id": 5, "from": 1, "to": 3, "type": 567,
               "description": "степенная функция с натуральным показателем задана на всей прямой"}
            ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 5.2: description array
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types" : [],
            "relation_types" : [],
            "nodes" : [],
            "relations" : [
              {"id": 5, "from": 1, "to": 3, "type": "is_defined_on",
               "description": []}
            ],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
}

TEST(StorageLoad, FailStateStream) {
  std::stringstream ss;
  ss.setstate(std::ios::failbit);
  EXPECT_FALSE(JsonStorage::Load(ss).has_value());
}

TEST(StorageSave, FailStateStream) {
  std::stringstream ss;
  ss.setstate(std::ios::failbit);
  GraphSnapshot g;
  EXPECT_FALSE(JsonStorage::Save({g, {}}, ss).has_value());
}

TEST(StorageLoad, RepeatedNodeTypeName) {
  // Правило 13/22: повтор имени типа в словаре — битые внешние данные,
  // а не случайность, которую можно проигнорировать.
  std::stringstream ss{R"({
          "format_version": 4,
          "node_types" : [
            {"name": "model", "color": "#4a90d9", "shape": "rect",
             "frame_color": "#2c5f94"},
            {"name": "model", "color": "#3ba895", "shape": "ellipse",
             "frame_color": "#000000"}
          ],
          "relation_types" : [],
          "nodes": [],
          "relations": [],
          "allowed_cycles": []
      })"};
  EXPECT_FALSE(JsonStorage::Load(ss).has_value());
}

TEST(StorageLoad, RepeatedRelationTypeName) {
  // То же для relation_types.
  std::stringstream ss{R"({
          "format_version": 4,
          "node_types" : [
            {"name": "model", "color": "#4a90d9", "shape": "rect",
             "frame_color": "#2c5f94"}
          ],
          "relation_types" : [
            {"name": "is_a", "color": "#000000", "arrow": "solid",
             "symmetric": false, "transitive": true},
            {"name": "is_a", "color": "#ffffff", "arrow": "dashed",
             "symmetric": false, "transitive": false}
          ],
          "nodes": [],
          "relations": [],
          "allowed_cycles": []
      })"};
  EXPECT_FALSE(JsonStorage::Load(ss).has_value());
}

TEST(StorageLoad, BrokenJson) {
  // Синтаксический уровень: JSON не разбирается парсером в принципе.
  // Отличие от Strange*-тестов: там вход валиден для парсера и дефект
  // семантический (один, изолированный — правило 22), здесь дефект —
  // сам синтаксис. Все сбои обязаны возвращать ошибку через LoadResult,
  // а не проскакивать наружу как исключение.

  // Тест 1: незакрытая скобка — документ обрывается посередине
  {
    std::stringstream ss{R"({
            "format_version": 2,
            "node_types" : [],
            "relation_types" : [],
            "nodes": [)"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 2: полностью не JSON
  {
    std::stringstream ss{"это не json"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 3: пустой ввод — парсер падает на пустом потоке
  {
    std::stringstream ss;
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 4: валидный JSON, но мусор после документа (строгий парсинг)
  {
    std::stringstream ss{R"({"format_version": 2}) это уже лишнее)"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 5: валидный JSON неверной формы — массив на верхнем уровне
  // вместо объекта (парсер проходит, доступ по ключам бросает type_error)
  {
    std::stringstream ss{"[1, 2, 3]"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }

  // Тест 6: литерал вместо значения — недопустимый токен внутри документа
  {
    std::stringstream ss{R"({
            "format_version": 2
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
}

TEST(StorageLoad, StrangePosition) {
  // position живёт внутри объекта узла и обязан быть объектом {"x", "y"}
  // с числовыми полями: битые внешние данные отклоняются через LoadResult.
  // Тест 1: x отсутствует
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types": [],
            "relation_types": [],
            "nodes": [{"id": 1, "title": "n", "type": "t", "position": {"y": 5}}],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 2: x — строка
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types": [],
            "relation_types": [],
            "nodes": [{"id": 1, "title": "n", "type": "t", "position": {"x": "широта", "y": 5}}],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 3: position — bool (не объект)
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types": [],
            "relation_types": [],
            "nodes": [{"id": 1, "title": "n", "type": "t", "position": true}],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Тест 4: position — число (не объект)
  {
    std::stringstream ss{R"({
            "format_version": 4,
            "node_types": [],
            "relation_types": [],
            "nodes": [{"id": 1, "title": "n", "type": "t", "position": 78}],
            "relations": [],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
}

namespace {

GraphSnapshot StorageSnapshotWithTypes() {
  GraphSnapshot src;
  src.ontology_node.emplace("nt", ravel::NodeTypeSnapshot("#112233", "rect", "#445566"));
  src.ontology_relation.emplace("rt", RelationTypeSnapshot("#112233", "solid", false, true));
  return src;
}

class FailingOutputBuffer : public std::streambuf {
 protected:
  std::streamsize xsputn(const char*, std::streamsize) override {
    return 0;
  }
  int overflow(int) override {
    return std::char_traits<char>::eof();
  }
};

}  // namespace

TEST(StorageLoadSave, AllowedCyclesRoundTrip) {
  const std::vector<std::vector<RelationId>> cycles{{1, 2, 3}, {7, 8}};
  std::stringstream stream;
  (void)JsonStorage::Save({StorageSnapshotWithTypes(), cycles}, stream);
  const auto doc = JsonStorage::Load(stream);
  ASSERT_TRUE(doc.has_value());
  EXPECT_EQ(doc->allowed_cycles, cycles);
}

TEST(StorageSave, WriteFailureAfterSerializationReturnsError) {
  FailingOutputBuffer buffer;
  std::ostream out(&buffer);
  const auto res = JsonStorage::Save({StorageSnapshotWithTypes(), {}}, out);
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error().code, StorageErrorCode::OutputFailed);
}

TEST(StorageLoad, AccumulatesIndependentErrorsAcrossSections) {
  // Несколько независимых дефектов в разных секциях (и два в одном узле)
  // должны прийти одним пакетом, а не прервать проверку на первом из них.
  std::stringstream ss{R"({
          "format_version": 4,
          "extra_root": true,
          "node_types": [
            {"name": 7, "color": "#000000", "shape": "rect", "frame_color": "#000000"},
            {"name": "ok", "shape": "rect", "frame_color": "#000000"}
          ],
          "relation_types": [],
          "nodes": [
            {"id": -1, "title": "n", "type": "t", "position": {"x": "a", "y": 0}}
          ],
          "relations": 42,
          "allowed_cycles": [[1, "x"]]
      })"};

  const auto res = JsonStorage::Load(ss);
  ASSERT_FALSE(res.has_value());
  const auto& errors = res.error();
  ASSERT_EQ(errors.size(), 7u);

  std::map<StorageErrorCode, int> counts;
  for (const auto& e : errors) {
    ++counts[e.code];
  }
  EXPECT_EQ(counts[StorageErrorCode::UnknownKey], 1);
  EXPECT_EQ(counts[StorageErrorCode::WrongFieldType], 4);
  EXPECT_EQ(counts[StorageErrorCode::MissingKey], 1);
  EXPECT_EQ(counts[StorageErrorCode::NonArray], 1);

  const bool has_nodes_id = std::ranges::any_of(errors, [](const auto& e) {
    return e.code == StorageErrorCode::WrongFieldType &&
           e.context.find("nodes[0].id") != std::string::npos;
  });
  const bool has_missing_color_e_what = std::ranges::any_of(errors, [](const auto& e) {
    return e.code == StorageErrorCode::MissingKey &&
           e.context.find("key 'color' not found") != std::string::npos;
  });
  EXPECT_TRUE(has_nodes_id);
  EXPECT_TRUE(has_missing_color_e_what);
}

TEST(StorageLoad, NextIdFieldsNotRequired) {
  // Счётчики вычисляются по живым id: файлу без next_id_* достаточно стандартных секций.
  std::stringstream ss{R"({
          "format_version": 4,
          "node_types": [],
          "relation_types": [],
          "nodes": [],
          "relations": [],
          "allowed_cycles": []
      })"};
  EXPECT_TRUE(JsonStorage::Load(ss).has_value());
}

TEST(StorageSave, DoesNotWriteNextIds) {
  std::stringstream out;
  (void)JsonStorage::Save({GraphSnapshot{}, {}}, out);
  EXPECT_EQ(out.str().find("next_id_"), std::string::npos);
}

TEST(StorageLoad, NullPositionRejected) {
  std::stringstream ss{R"({
          "format_version": 4,
          "node_types": [],
          "relation_types": [],
          "nodes": [{"id": 1, "title": "n", "type": "t", "position": null}],
          "relations": [],
          "allowed_cycles": []
      })"};
  EXPECT_FALSE(JsonStorage::Load(ss).has_value());
}

TEST(StorageSave, PositionInsideNodeWithoutTopLevelPositions) {
  GraphSnapshot src;
  src.ontology_node.emplace("model", ravel::NodeTypeSnapshot("#002030", "rect", "#a0500b"));
  src.nodes.push_back(ravel::NodeSnapshot{1, "n", "model", "", 1, ravel::Position{3.5, -2.0}});
  std::stringstream saved;
  (void)JsonStorage::Save({src, {}}, saved);
  const std::string text = saved.str();
  EXPECT_EQ(text.find("\n  \"positions\""), std::string::npos);
  EXPECT_NE(text.find("\"position\""), std::string::npos);

  std::stringstream in(text);
  const GraphSnapshot dest = JsonStorage::Load(in)->snapshot;
  ASSERT_EQ(dest.nodes.size(), 1u);
  EXPECT_EQ(dest.nodes[0].position, (ravel::Position{3.5, -2.0}));
}

TEST(StorageLoad, UnknownKeysRejected) {
  // Лишний ключ на верхнем уровне (в т.ч. устаревший positions) отклоняется явно.
  {
    std::stringstream ss{R"({
            "format_version": 4, "node_types": [], "relation_types": [],
            "nodes": [], "relations": [], "positions": [], "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Лишний ключ в объекте узла.
  {
    std::stringstream ss{R"({
            "format_version": 4, "node_types": [], "relation_types": [],
            "nodes": [{"id": 1, "title": "n", "type": "t",
                         "position": {"x": 0, "y": 0}, "color": "red"}],
            "relations": [], "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  // Лишний ключ внутри position.
  {
    std::stringstream ss{R"({
            "format_version": 4, "node_types": [], "relation_types": [],
            "nodes": [{"id": 1, "title": "n", "type": "t",
                         "position": {"x": 0, "y": 0, "z": 1}}],
            "relations": [], "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
}

TEST(StorageLoad, NegativeIdsRejected) {
  // Без проверки is_number_unsigned() отрицательный id молча заворачивался бы в uint64_t.
  {
    std::stringstream ss{R"({
            "format_version": 4, "node_types": [], "relation_types": [],
            "nodes": [{"id": -1, "title": "n", "type": "t", "position": {"x": 0, "y": 0}}],
            "relations": [], "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
  {
    std::stringstream ss{R"({
            "format_version": 4, "node_types": [], "relation_types": [], "nodes": [],
            "relations": [{"id": 0, "from": -1, "to": 0, "type": "rt"}],
            "allowed_cycles": []
        })"};
    EXPECT_FALSE(JsonStorage::Load(ss).has_value());
  }
}

TEST(StorageSave, InvalidUtf8ReturnsError) {
  // nlohmann при dump(2) кидает json::type_error на невалидном UTF-8 — наружу должен
  // возвращаться код InvalidUTF8 в SaveResult, а не сырой json::exception.
  GraphSnapshot src;
  src.nodes.push_back(ravel::NodeSnapshot{
      0, std::string{static_cast<char>(0xFF), static_cast<char>(0xFE)}, "t", "", 1, {0.0, 0.0}});
  std::stringstream out;
  const auto res = JsonStorage::Save({src, {}}, out);
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error().code, StorageErrorCode::InvalidUTF8);
}

TEST(StorageLoad, NonArraySectionsAndMalformedElementsReportSchemaErrors) {
  {
    std::stringstream ss{R"({
      "format_version": 4,
      "node_types": {},
      "relation_types": "not-array",
      "nodes": 5,
      "relations": null,
      "allowed_cycles": {}
    })"};
    const auto res = JsonStorage::Load(ss);
    ASSERT_FALSE(res.has_value());
    int non_array = 0;
    for (const auto& e : res.error()) {
      if (e.code == StorageErrorCode::NonArray) {
        ++non_array;
      }
    }
    EXPECT_EQ(non_array, 5);
  }
  {
    std::stringstream ss{R"({
      "format_version": 4,
      "node_types": [7, {"name": 1, "color": 2, "shape": 3, "frame_color": 4}],
      "relation_types": [null, {"name": 1, "color": 2, "arrow": 3, "symmetric": "no", "transitive": 5}],
      "nodes": ["bad"],
      "relations": [false],
      "allowed_cycles": [[1, -2, 3.5, "x"], 42]
    })"};
    const auto res = JsonStorage::Load(ss);
    ASSERT_FALSE(res.has_value());
    bool saw_non_object = false;
    bool saw_wrong_type = false;
    bool saw_non_array = false;
    for (const auto& e : res.error()) {
      saw_non_object = saw_non_object || e.code == StorageErrorCode::NonObject;
      saw_wrong_type = saw_wrong_type || e.code == StorageErrorCode::WrongFieldType;
      saw_non_array = saw_non_array || e.code == StorageErrorCode::NonArray;
    }
    EXPECT_TRUE(saw_non_object);
    EXPECT_TRUE(saw_wrong_type);
    EXPECT_TRUE(saw_non_array);
  }
}
