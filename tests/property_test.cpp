// Property-based тесты: случайные последовательности операций
// (add/delete/move/раскладка/round-trip) с проверкой инвариантов после
// каждого шага и тремя оракулами на всю последовательность.
//
// Детерминизм: собственный PRNG с фиксированными сидами — CI воспроизводит
// любой прогон по номеру сида. Зависимости (rapidcheck и т.п.) намеренно не
// берём: генератор и оракулы — это ~150 строк, владение ими своё.
//
// Оракулы (по нарастанию силы):
//   1. полный undo  — живое состояние равно исходному (онтология, сущности,
//                     позиции). Строго говоря, SessionEqual бит-в-бит нельзя:
//                     «тихие трупы» позиций удалённых узлов в памяти остаются
//                     по дизайну (implementation.md R14), но ToSnapshot их не видит.
//   2. полный redo  — после Redo до конца граф бит-в-бит равен состоянию
//                     на момент undo (воспроизводимость replay, включая
//                     эффекты санкционного обхода раскладки);
//   3. round-trip   — Save/Load/FromSnapshot на случайных чекпоинтах
//                     сохраняет ToSnapshot целиком.
//                     Контракт storage — снапшотный: «трупы» позиций в файл
//                     не пишутся (R14), поэтому сравнение через SessionEqual
//                     было бы заведомо ложным срабатыванием.
//
// Операция kLayoutPlace мутирует Graph в обход летописи намеренно: первое
// (вычисленное) позиционирование — инициализация, а не действие пользователя
// (implementation.md R14, «политика позиций»), санкционный обход.

#include "algorithms.hpp"
#include "command.hpp"
#include "controller.hpp"
#include "graph.hpp"
#include "graphsnapshot.hpp"
#include "storage.hpp"
#include "temp_dir.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include <gtest/gtest.h>

namespace {

// xorshift32: компактный детерминированный PRNG. Сид 0 подменяется на 1
// (для xorshift нулевое состояние вырождено).
class Rng {
 public:
  explicit Rng(std::uint32_t seed) : state_(seed == 0 ? 1 : seed) {
  }

  std::uint32_t Next() {
    state_ ^= state_ << 13;
    state_ ^= state_ >> 17;
    state_ ^= state_ << 5;
    return state_;
  }

  std::size_t Below(std::size_t n) {
    return static_cast<std::size_t>(Next() % n);
  }

  double Coord() {
    return static_cast<double>(Next() % 2001) - 1000.0;
  }

 private:
  std::uint32_t state_;
};

// Инварианты по наблюдаемой части API (без доступа к приватным полям):
// концы живого ребра живы (инвариант 4), позиция читается для каждого живого
// узла (наблюдаемая часть инварианта 8).
void CheckInvariants(const ravel::Graph& g) {
  g.ForEachLiveNode([&g](ravel::NodeId id, const ravel::Node& node) {
    EXPECT_NO_THROW((void)g.GetPosition(id));
    EXPECT_NO_THROW((void)g.ResolveNode(node.type)) << "live node with unknown type: " << node.type;
    return true;
  });
  std::set<std::tuple<ravel::NodeId, ravel::NodeId, std::string>> live_tuples;
  g.ForEachLiveRelation([&g, &live_tuples](ravel::RelationId, const ravel::Relation& relation) {
    EXPECT_TRUE(g.HasNode(relation.from));
    EXPECT_TRUE(g.HasNode(relation.to));
    const bool symmetric = g.ResolveRelation(relation.type).symmetric;
    // Для symmetric доменная связь неупорядочена: канонизируем концы (min, max).
    const ravel::NodeId lo = symmetric ? std::min(relation.from, relation.to) : relation.from;
    const ravel::NodeId hi = symmetric ? std::max(relation.from, relation.to) : relation.to;
    EXPECT_TRUE(live_tuples.insert({lo, hi, relation.type}).second)
        << "duplicate live (from, to, type): " << relation.from << " -> " << relation.to << " ["
        << relation.type << "]";
    return true;
  });
}

void RoundTrip(const ravel::Graph& g) {
  // In-memory FromSnapshot(ToSnapshot()) plus full JSON Save/Load/FromSnapshot.
  const ravel::Graph rebuilt = ravel::Graph::FromSnapshot(g.ToSnapshot()).value();
  EXPECT_TRUE(rebuilt.ToSnapshot() == g.ToSnapshot())
      << "FromSnapshot(ToSnapshot()) разошёлся с оригиналом";

  std::stringstream stream;
  (void)ravel::storage::JsonStorage::Save({g.ToSnapshot(), {}}, stream);
  const auto loaded = ravel::storage::JsonStorage::Load(stream);
  ASSERT_TRUE(loaded.has_value());
  const ravel::storage::FileDoc& doc = *loaded;
  const ravel::Graph restored = ravel::Graph::FromSnapshot(doc.snapshot).value();
  EXPECT_TRUE(restored.ToSnapshot() == g.ToSnapshot()) << "round-trip разошёлся с оригиналом";
  EXPECT_TRUE(doc.allowed_cycles.empty());
}

constexpr std::array<std::string_view, 2> kNodeTypes = {"nt", "nt2"};
constexpr std::array<std::string_view, 3> kRelationTypes = {"rt", "rt2", "rt3"};

void AddTypes(ravel::Graph& g) {
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddNodeType("nt2", "#445566", ravel::Shape::oval, "#112233");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, true);
  g.AddRelationType("rt2", "#445566", ravel::Arrow::dashed, false, false);
  g.AddRelationType("rt3", "#778899", ravel::Arrow::dotted, true, false);
}

std::string RandomType(Rng& rng) {
  return std::string(kRelationTypes.at(rng.Below(3)));
}

std::string RandomNodeType(Rng& rng) {
  return std::string(kNodeTypes.at(rng.Below(2)));
}

std::size_t CheckAdvisorOracles(const ravel::Graph& g) {
  const std::vector<std::vector<ravel::RelationId>> hints = ravel::FindCycleHints(g);
  for (const auto& hint : hints) {
    EXPECT_FALSE(hint.empty());
    if (hint.empty() || !g.HasRelation(hint.front())) {
      ADD_FAILURE() << "cycle hint is empty or contains a dead relation";
      continue;
    }
    std::set<ravel::RelationId> edge_ids;
    std::set<ravel::NodeId> vertices;
    const ravel::Relation first = g.GetRelation(hint.front());
    const ravel::NodeId start = first.from;
    ravel::NodeId current = start;
    for (const ravel::RelationId id : hint) {
      if (!g.HasRelation(id)) {
        ADD_FAILURE() << "cycle hint contains a dead relation";
        continue;
      }
      const ravel::Relation relation = g.GetRelation(id);
      EXPECT_EQ(relation.from, current) << "cycle hint edges do not form a path";
      EXPECT_TRUE(edge_ids.insert(id).second) << "repeated relation id inside a hint";
      EXPECT_TRUE(vertices.insert(relation.from).second) << "repeated vertex inside a hint";
      EXPECT_EQ(relation.type, first.type) << "cycle hint crosses relation types";
      EXPECT_FALSE(g.ResolveRelation(relation.type).symmetric);
      current = relation.to;
    }
    EXPECT_EQ(current, start) << "cycle hint path is not closed";
  }

  std::vector<std::size_t> degree(g.NodeSlotCount(), 0);
  g.ForEachLiveRelation([&degree](ravel::RelationId, const ravel::Relation& relation) {
    degree[relation.from] = std::min<std::size_t>(255, degree[relation.from] + 1);
    if (relation.to != relation.from) {
      degree[relation.to] = std::min<std::size_t>(255, degree[relation.to] + 1);
    }
    return true;
  });
  std::vector<std::uint8_t> expected(g.NodeSlotCount(), 0);
  for (std::size_t i = 0; i < expected.size(); ++i) {
    if (degree[i] >= 6) {
      expected[i] = static_cast<std::uint8_t>(degree[i] - 5);
    }
  }
  EXPECT_EQ(ravel::FindHubHints(g), expected);
  return hints.size();
}

void RunFuzz(std::uint32_t seed) {
  Rng rng(seed);
  ravel::Graph g;
  AddTypes(g);
  const ravel::Graph initial = g;  // оракул полного undo: конечная цель отката

  ravel::app::CommandChronicle chronicle;
  std::vector<ravel::NodeId> created_nodes;
  std::vector<ravel::RelationId> created_relations;
  std::vector<ravel::NodeId> positioned;
  std::size_t executed = 0;  // число команд в летописи (redo-граница)

  auto live_nodes = [&g, &created_nodes]() {
    std::vector<ravel::NodeId> live;
    for (ravel::NodeId id : created_nodes) {
      if (g.HasNode(id)) {
        live.push_back(id);
      }
    }
    return live;
  };
  auto live_relations = [&g, &created_relations]() {
    std::vector<ravel::RelationId> live;
    for (ravel::RelationId id : created_relations) {
      if (g.HasRelation(id)) {
        live.push_back(id);
      }
    }
    return live;
  };

  constexpr int kOps = 150;
  for (int step = 0; step < kOps; ++step) {
    const std::size_t dice = rng.Below(100);
    if (dice < 20) {
      ravel::app::AddNodeCmd cmd{.title = "n", .type = RandomNodeType(rng), .description = ""};
      ASSERT_TRUE(chronicle.Execute(cmd, g).has_value()) << "seed " << seed << " op " << step;
      // Execute takes the command by value: the caller's copy never receives
      // obtained_id. Ids within a session are never reused (ADR-002), so the
      // new node occupies the last allocated slot.
      created_nodes.push_back(g.NodeSlotCount() - 1);
      ++executed;
    } else if (dice < 40) {
      std::vector<ravel::NodeId> live = live_nodes();
      if (live.size() < 2) {
        continue;
      }
      // Loops (from == to) are legal in the current model — the from != to
      // invariant was deliberately left out — so independent picks are fine.
      const ravel::NodeId from = live[rng.Below(live.size())];
      const ravel::NodeId to = live[rng.Below(live.size())];
      const std::string type = RandomType(rng);
      if (g.ResolveRelationId(from, to, type).has_value()) {
        continue;  // дубликат (from, to, type) запрещён
      }
      ravel::app::AddRelationCmd cmd{.from = from, .to = to, .type = type, .description = ""};
      ASSERT_TRUE(chronicle.Execute(cmd, g).has_value()) << "seed " << seed << " op " << step;
      created_relations.push_back(g.RelationSlotCount() - 1);
      ++executed;
      RoundTrip(g);
    } else if (dice < 52) {
      std::vector<ravel::NodeId> live = live_nodes();
      if (live.empty()) {
        continue;
      }
      std::set<ravel::NodeId> victims;
      const std::size_t count = 1 + rng.Below(3);
      for (std::size_t k = 0; k < count && !live.empty(); ++k) {
        const std::size_t index = rng.Below(live.size());
        victims.insert(live[index]);
        live.erase(live.begin() + static_cast<std::ptrdiff_t>(index));
      }
      ravel::app::DeleteCmd cmd{victims, {}, {}};
      ASSERT_TRUE(chronicle.Execute(cmd, g).has_value()) << "seed " << seed << " op " << step;
      ++executed;
      RoundTrip(g);
    } else if (dice < 62) {
      std::vector<ravel::RelationId> live = live_relations();
      if (live.empty()) {
        continue;
      }
      std::set<ravel::RelationId> victims;
      const std::size_t count = 1 + rng.Below(3);
      for (std::size_t k = 0; k < count && !live.empty(); ++k) {
        const std::size_t index = rng.Below(live.size());
        victims.insert(live[index]);
        live.erase(live.begin() + static_cast<std::ptrdiff_t>(index));
      }
      ravel::app::DeleteCmd cmd{{}, victims, {}};
      ASSERT_TRUE(chronicle.Execute(cmd, g).has_value()) << "seed " << seed << " op " << step;
      ++executed;
      RoundTrip(g);
    } else if (dice < 78) {
      const std::vector<ravel::RelationId> live = live_relations();
      if (live.empty()) {
        continue;
      }
      const ravel::RelationId id = live[rng.Below(live.size())];
      const std::string type = RandomType(rng);
      ravel::app::ChangeRelationCmd cmd{
          .id = id, .type = type, .description = "changed-" + std::to_string(step)};
      const ravel::Graph before = g;
      try {
        ASSERT_TRUE(chronicle.Execute(cmd, g).has_value()) << "seed " << seed << " op " << step;
        ++executed;
        RoundTrip(g);
      } catch (const ravel::DomainError&) {
        // Отклонённый дубль не должен ни менять граф, ни попадать в летопись.
        EXPECT_TRUE(g.SessionEqual(before));
        EXPECT_EQ(chronicle.bookmark(), executed);
      }
    } else if (dice < 88) {
      if (positioned.empty()) {
        continue;
      }
      const ravel::NodeId id = positioned[rng.Below(positioned.size())];
      if (!g.HasNode(id)) {
        continue;  // узел умер — запись в positioned устарела, это нормально
      }
      ravel::app::MoveNodeCmd cmd{id, {0.0, 0.0}, {rng.Coord(), rng.Coord()}};
      ASSERT_TRUE(chronicle.Execute(cmd, g).has_value()) << "seed " << seed << " op " << step;
      ++executed;
    } else if (dice < 95) {
      // kLayoutPlace: первое позиционирование мимо летописи (см. шапку
      // файла). Позиция по умолчанию {0, 0} уже задана, поэтому признак
      // «ещё не размещён раскладкой» — отсутствие id в positioned.
      // Повторная раскладка размещённого узла вне контракта R14 и ломала
      // бы согласованность replay при undo/redo.
      const std::vector<ravel::NodeId> live = live_nodes();
      std::vector<ravel::NodeId> candidates;
      for (ravel::NodeId id : live) {
        if (std::ranges::find(positioned, id) == positioned.end()) {
          candidates.push_back(id);
        }
      }
      if (candidates.empty()) {
        continue;
      }
      const ravel::NodeId id = candidates[rng.Below(candidates.size())];
      g.MoveNode(id, {rng.Coord(), rng.Coord()});
      positioned.push_back(id);
    } else {
      RoundTrip(g);
    }
    CheckInvariants(g);
    (void)CheckAdvisorOracles(g);
  }

  const ravel::Graph before_undo = g;  // оракул полного redo

  while (chronicle.bookmark() > 0) {
    ASSERT_TRUE(chronicle.Undo(g).has_value()) << "undo seed " << seed;
    CheckInvariants(g);
  }
  EXPECT_TRUE(g.ToSnapshot() == initial.ToSnapshot())
      << "полный undo не вернул исходное живое состояние, seed " << seed;

  while (chronicle.bookmark() < executed) {
    ASSERT_TRUE(chronicle.Redo(g).has_value()) << "redo seed " << seed;
    CheckInvariants(g);
  }
  EXPECT_TRUE(g.SessionEqual(before_undo)) << "полный redo не вернул состояние, seed " << seed;

  RoundTrip(g);
}

TEST(GraphProperty, RandomSequencesFullUndoRedoRoundTrip) {
  for (std::uint32_t seed = 1; seed <= 25; ++seed) {
    RunFuzz(seed);
  }
}

struct ControllerState {
  std::vector<ravel::app::NodeView> nodes;
  std::vector<ravel::app::RelationView> relations;
  std::vector<std::string> node_types;
  std::vector<std::string> relation_types;
};

ControllerState Capture(const ravel::app::Controller& c) {
  return {c.Nodes(), c.Relations(), c.NodeTypeNames(), c.RelationTypeNames()};
}

bool operator==(const ControllerState& a, const ControllerState& b) {
  const auto nodes_equal = [](const ravel::app::NodeView& x, const ravel::app::NodeView& y) {
    return x.id == y.id && x.title == y.title && x.description == y.description &&
           x.size == y.size && x.position == y.position && x.type == y.type && x.color == y.color &&
           x.shape == y.shape && x.frame_color == y.frame_color;
  };
  const auto relations_equal = [](const ravel::app::RelationView& x,
                                  const ravel::app::RelationView& y) {
    return x.id == y.id && x.from == y.from && x.to == y.to && x.description == y.description &&
           x.type == y.type && x.color == y.color && x.arrow == y.arrow &&
           x.symmetric == y.symmetric;
  };
  return a.node_types == b.node_types && a.relation_types == b.relation_types &&
         std::equal(a.nodes.begin(), a.nodes.end(), b.nodes.begin(), b.nodes.end(), nodes_equal) &&
         std::equal(a.relations.begin(), a.relations.end(), b.relations.begin(), b.relations.end(),
                    relations_equal);
}

template <typename Id>
std::set<Id> RandomVictims(std::vector<Id> live, Rng& rng) {
  std::set<Id> victims;
  const std::size_t count = 1 + rng.Below(3);
  for (std::size_t k = 0; k < count && !live.empty(); ++k) {
    const std::size_t index = rng.Below(live.size());
    victims.insert(live[index]);
    live.erase(live.begin() + static_cast<std::ptrdiff_t>(index));
  }
  return victims;
}

std::vector<ravel::NodeId> LiveNodeIds(const ravel::app::Controller& c) {
  std::vector<ravel::NodeId> ids;
  for (const auto& node : c.Nodes()) {
    ids.push_back(node.id);
  }
  return ids;
}

std::vector<ravel::RelationId> LiveRelationIds(const ravel::app::Controller& c) {
  std::vector<ravel::RelationId> ids;
  for (const auto& relation : c.Relations()) {
    ids.push_back(relation.id);
  }
  return ids;
}

void RunControllerFuzz(std::uint32_t seed) {
  Rng rng(seed);
  ravel::tests::TempDir temp_dir;
  const std::filesystem::path source = temp_dir.path() / "controller_property.json";
  {
    ravel::Graph g;
    AddTypes(g);
    std::ofstream out(source, std::ios::binary);
    (void)ravel::storage::JsonStorage::Save({g.ToSnapshot(), {}}, out);
  }

  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(source).has_value());
  std::error_code ec;
  std::filesystem::remove(source, ec);
  const ControllerState initial = Capture(c);
  std::size_t executed = 0;

  constexpr int kOps = 100;
  for (int step = 0; step < kOps; ++step) {
    const std::size_t dice = rng.Below(100);
    ravel::app::CommandResult result;
    if (dice < 20) {
      result = c.AddNode("node-" + std::to_string(step), RandomNodeType(rng), "description",
                         1.0 + step, ravel::Position{rng.Coord(), rng.Coord()});
    } else if (dice < 35) {
      const auto nodes = LiveNodeIds(c);
      if (nodes.empty()) {
        continue;
      }
      const ravel::NodeId from = nodes[rng.Below(nodes.size())];
      const ravel::NodeId to = nodes[rng.Below(nodes.size())];
      const std::string type = RandomType(rng);
      const auto relations = c.Relations();
      if (std::any_of(relations.begin(), relations.end(), [&](const auto& r) {
            return r.from == from && r.to == to && r.type == type;
          })) {
        continue;  // дубликат (from, to, type) запрещён
      }
      result = c.AddRelation(from, to, type, "relation-" + std::to_string(step));
    } else if (dice < 50) {
      const auto nodes = LiveNodeIds(c);
      if (nodes.empty()) {
        continue;
      }
      result = c.Delete(RandomVictims(nodes, rng), {});
    } else if (dice < 60) {
      const auto relations = LiveRelationIds(c);
      if (relations.empty()) {
        continue;
      }
      result = c.Delete({}, RandomVictims(relations, rng));
    } else if (dice < 70) {
      const auto nodes = LiveNodeIds(c);
      const auto relations = LiveRelationIds(c);
      if (nodes.empty() && relations.empty()) {
        continue;
      }
      result = c.Delete(
          nodes.empty() ? std::set<ravel::NodeId>{} : RandomVictims(nodes, rng),
          relations.empty() ? std::set<ravel::RelationId>{} : RandomVictims(relations, rng));
    } else if (dice < 80) {
      const auto nodes = LiveNodeIds(c);
      if (nodes.empty()) {
        continue;
      }
      result = c.MoveNode(nodes[rng.Below(nodes.size())], {rng.Coord(), rng.Coord()});
    } else if (dice < 90) {
      const auto nodes = c.Nodes();
      if (nodes.empty()) {
        continue;
      }
      const auto& node = nodes[rng.Below(nodes.size())];
      result = c.ChangeNode(node.id, "changed-" + std::to_string(step), RandomNodeType(rng),
                            "changed-description-" + std::to_string(step), 2.0 + step);
    } else {
      const auto relations = c.Relations();
      if (relations.empty()) {
        continue;
      }
      const auto& relation = relations[rng.Below(relations.size())];
      const std::string type = RandomType(rng);
      const bool collides = std::any_of(relations.begin(), relations.end(), [&](const auto& r) {
        return r.id != relation.id && r.from == relation.from && r.to == relation.to &&
               r.type == type;
      });
      if (collides) {
        continue;  // ChangeRelation бросает DomainError на дубле вместо CommandError
      }
      result = c.ChangeRelation(relation.id, type, "changed-relation-" + std::to_string(step));
    }
    ASSERT_TRUE(result.has_value()) << "seed " << seed << " op " << step;
    ++executed;
  }

  const ControllerState before_undo = Capture(c);
  for (std::size_t i = 0; i < executed; ++i) {
    ASSERT_TRUE(c.Undo().has_value()) << "undo seed " << seed << " step " << i;
  }
  EXPECT_TRUE(Capture(c) == initial) << "полный undo контроллера, seed " << seed;
  const auto undo_at_bottom = c.Undo();
  ASSERT_FALSE(undo_at_bottom.has_value());
  EXPECT_EQ(undo_at_bottom.error(), ravel::app::CommandError::NothingToUndo);

  for (std::size_t i = 0; i < executed; ++i) {
    ASSERT_TRUE(c.Redo().has_value()) << "redo seed " << seed << " step " << i;
  }
  EXPECT_TRUE(Capture(c) == before_undo) << "полный redo контроллера, seed " << seed;
  const auto redo_at_top = c.Redo();
  ASSERT_FALSE(redo_at_top.has_value());
  EXPECT_EQ(redo_at_top.error(), ravel::app::CommandError::NothingToRedo);
}

TEST(ControllerProperty, RandomSequencesFullUndoRedo) {
  for (std::uint32_t seed = 1; seed <= 10; ++seed) {
    RunControllerFuzz(seed);
  }
}

std::vector<ravel::NodeId> LiveIdsOf(const ravel::Graph& g) {
  std::vector<ravel::NodeId> ids;
  g.ForEachLiveNode([&ids](ravel::NodeId id, const ravel::Node&) {
    ids.push_back(id);
    return true;
  });
  return ids;
}

std::vector<ravel::RelationId> LiveRelIdsOf(const ravel::Graph& g) {
  std::vector<ravel::RelationId> ids;
  g.ForEachLiveRelation([&ids](ravel::RelationId id, const ravel::Relation&) {
    ids.push_back(id);
    return true;
  });
  return ids;
}

template <typename Id>
std::set<Id> RandomSetSubset(const std::set<Id>& values, Rng& rng) {
  std::set<Id> subset;
  for (Id id : values) {
    if (rng.Below(2) == 0) {
      subset.insert(id);
    }
  }
  return subset;
}

template <typename Id>
std::set<Id> RandomMaybeEmptySubset(std::vector<Id> live, Rng& rng) {
  std::set<Id> subset;
  for (Id id : live) {
    if (rng.Below(4) == 0) {
      subset.insert(id);
    }
  }
  return subset;
}

struct DirectStats {
  std::size_t edge_adds_ok = 0;
  std::size_t type_changes_ok = 0;
  std::size_t restores_ok = 0;
  std::size_t restores_rejected = 0;
  std::size_t changes_rejected = 0;
};

DirectStats operator+(DirectStats a, const DirectStats& b) {
  return {a.edge_adds_ok + b.edge_adds_ok, a.type_changes_ok + b.type_changes_ok,
          a.restores_ok + b.restores_ok, a.restores_rejected + b.restores_rejected,
          a.changes_rejected + b.changes_rejected};
}

// Прямые вызовы Graph без CommandChronicle: ветвления Delete -> Add -> Restore
// не по LIFO (любые подмножества Restorable), смена типов и ожидаемые отказы DomainError.
DirectStats RunDirectGraphFuzz(std::uint32_t seed) {
  Rng rng(seed);
  ravel::Graph g;
  AddTypes(g);
  std::set<ravel::NodeId> restorable_nodes;
  std::set<ravel::RelationId> restorable_relations;
  DirectStats stats;

  constexpr int kOps = 250;
  for (int step = 0; step < kOps; ++step) {
    const std::size_t dice = rng.Below(100);
    if (dice < 18) {
      const double size = 0.5 + static_cast<double>(rng.Below(20));
      g.AddNode("dn" + std::to_string(step), RandomNodeType(rng), "", size,
                {rng.Coord(), rng.Coord()});
    } else if (dice < 38) {
      const std::vector<ravel::NodeId> live = LiveIdsOf(g);
      if (live.size() < 2) {
        continue;
      }
      const ravel::NodeId from = live[rng.Below(live.size())];
      const ravel::NodeId to = live[rng.Below(live.size())];
      const std::string type = RandomType(rng);
      const ravel::Graph before = g;
      try {
        g.AddRelation(from, to, type);
        ++stats.edge_adds_ok;
        RoundTrip(g);
      } catch (const ravel::DomainError&) {
        EXPECT_TRUE(g.SessionEqual(before)) << "rejected AddRelation mutated graph, seed " << seed;
      }
    } else if (dice < 52) {
      std::set<ravel::NodeId> nset = RandomMaybeEmptySubset(LiveIdsOf(g), rng);
      const std::set<ravel::RelationId> rset = RandomMaybeEmptySubset(LiveRelIdsOf(g), rng);
      if (nset.empty() && rset.empty()) {
        continue;
      }
      const std::set<ravel::RelationId> deleted = g.Delete(nset, rset);
      restorable_relations.insert(deleted.begin(), deleted.end());
      for (ravel::NodeId id : nset) {
        restorable_nodes.insert(id);
      }
      RoundTrip(g);
    } else if (dice < 72) {
      // Non-LIFO restore: произвольные подмножества любых Restorable id,
      // а не только последнего удалённого пакета.
      const std::set<ravel::NodeId> rn = RandomSetSubset(restorable_nodes, rng);
      const std::set<ravel::RelationId> rr = RandomSetSubset(restorable_relations, rng);
      if (rn.empty() && rr.empty()) {
        continue;
      }
      const ravel::Graph before = g;
      try {
        g.Restore(rn, rr);
        for (ravel::NodeId id : rn) {
          restorable_nodes.erase(id);
        }
        for (ravel::RelationId id : rr) {
          restorable_relations.erase(id);
        }
        ++stats.restores_ok;
        RoundTrip(g);
      } catch (const ravel::DomainError&) {
        EXPECT_TRUE(g.SessionEqual(before)) << "rejected Restore mutated graph, seed " << seed;
        ++stats.restores_rejected;
      }
    } else if (dice < 86) {
      const std::vector<ravel::RelationId> live = LiveRelIdsOf(g);
      if (live.empty()) {
        continue;
      }
      const ravel::RelationId id = live[rng.Below(live.size())];
      const std::string old_type = g.GetRelation(id).type;
      const std::string type = RandomType(rng);
      const ravel::Graph before = g;
      try {
        g.ChangeRelation(id, type, "dc" + std::to_string(step));
        if (type != old_type) {
          ++stats.type_changes_ok;
        }
        RoundTrip(g);
      } catch (const ravel::DomainError&) {
        EXPECT_TRUE(g.SessionEqual(before))
            << "rejected ChangeRelation mutated graph, seed " << seed;
        ++stats.changes_rejected;
      }
    } else if (dice < 94) {
      const std::vector<ravel::NodeId> live = LiveIdsOf(g);
      if (live.empty()) {
        continue;
      }
      const ravel::NodeId id = live[rng.Below(live.size())];
      const ravel::Node& cur = g.GetNode(id);
      g.ChangeNode(id, cur.title, RandomNodeType(rng), cur.description, cur.size);
      RoundTrip(g);
    } else {
      const std::vector<ravel::NodeId> live = LiveIdsOf(g);
      if (live.empty()) {
        continue;
      }
      g.MoveNode(live[rng.Below(live.size())], {rng.Coord(), rng.Coord()});
    }
    CheckInvariants(g);
    (void)CheckAdvisorOracles(g);
  }
  CheckInvariants(g);
  (void)CheckAdvisorOracles(g);
  RoundTrip(g);
  return stats;
}

TEST(GraphProperty, DirectNonChronicleMutationsRespectInvariants) {
  DirectStats total;
  for (std::uint32_t seed = 1; seed <= 40; ++seed) {
    total = total + RunDirectGraphFuzz(seed);
  }
  // Генератор обязан реально проходить обе ветки — успех и отказ с инвариантом.
  EXPECT_GT(total.edge_adds_ok, 0U);
  EXPECT_GT(total.type_changes_ok, 0U);
  EXPECT_GT(total.restores_ok, 0U);
  EXPECT_GT(total.restores_rejected, 0U);
  EXPECT_GT(total.changes_rejected, 0U);
}

struct AdvisorStats {
  std::size_t cycle_hints = 0;
  std::size_t restores_ok = 0;
  std::size_t restores_rejected = 0;
};

AdvisorStats operator+(AdvisorStats a, const AdvisorStats& b) {
  return {a.cycle_hints + b.cycle_hints, a.restores_ok + b.restores_ok,
          a.restores_rejected + b.restores_rejected};
}

AdvisorStats RunAdvisorFuzz(std::uint32_t seed) {
  Rng rng(seed);
  ravel::Graph g;
  AddTypes(g);
  for (int i = 0; i < 8; ++i) {
    g.AddNode("n", "nt");
  }
  std::set<ravel::NodeId> restorable_nodes;
  std::set<ravel::RelationId> restorable_relations;
  AdvisorStats stats;

  for (int step = 0; step < 150; ++step) {
    const std::size_t dice = rng.Below(100);
    if (dice < 18) {
      g.AddNode("n", RandomNodeType(rng));
    } else if (dice < 48) {
      const std::vector<ravel::NodeId> live = LiveIdsOf(g);
      if (live.empty()) {
        continue;
      }
      const ravel::NodeId from = live[rng.Below(live.size())];
      const ravel::NodeId to = live[rng.Below(live.size())];
      const std::string type = RandomType(rng);
      if (!g.ResolveRelationId(from, to, type).has_value()) {
        g.AddRelation(from, to, type);
      }
    } else if (dice < 62) {
      const std::set<ravel::NodeId> nodes = RandomMaybeEmptySubset(LiveIdsOf(g), rng);
      const std::set<ravel::RelationId> relations = RandomMaybeEmptySubset(LiveRelIdsOf(g), rng);
      if (nodes.empty() && relations.empty()) {
        continue;
      }
      const auto deleted = g.Delete(nodes, relations);
      restorable_relations.insert(deleted.begin(), deleted.end());
      restorable_nodes.insert(nodes.begin(), nodes.end());
    } else if (dice < 72) {
      const std::set<ravel::RelationId> relations = RandomMaybeEmptySubset(LiveRelIdsOf(g), rng);
      if (relations.empty()) {
        continue;
      }
      const auto deleted = g.Delete({}, relations);
      restorable_relations.insert(deleted.begin(), deleted.end());
    } else if (dice < 86) {
      const std::set<ravel::NodeId> nodes = RandomSetSubset(restorable_nodes, rng);
      const std::set<ravel::RelationId> relations = RandomSetSubset(restorable_relations, rng);
      if (nodes.empty() && relations.empty()) {
        continue;
      }
      try {
        g.Restore(nodes, relations);
        for (const ravel::NodeId id : nodes) {
          restorable_nodes.erase(id);
        }
        for (const ravel::RelationId id : relations) {
          restorable_relations.erase(id);
        }
        ++stats.restores_ok;
      } catch (const ravel::DomainError&) {
        ++stats.restores_rejected;
      }
    } else {
      const std::vector<ravel::NodeId> live = LiveIdsOf(g);
      if (live.empty()) {
        continue;
      }
      g.MoveNode(live[rng.Below(live.size())], {rng.Coord(), rng.Coord()});
    }
    CheckInvariants(g);
    stats.cycle_hints += CheckAdvisorOracles(g);
  }

  // Force saturation after the random graph: a star exceeds uint8_t capacity.
  const std::vector<ravel::NodeId> live = LiveIdsOf(g);
  const ravel::NodeId center = live.empty() ? g.AddNode("center", "nt") : live.back();
  for (int i = 0; i < 260; ++i) {
    const ravel::NodeId leaf = g.AddNode("leaf", "nt");
    g.AddRelation(center, leaf, "rt");
  }
  (void)CheckAdvisorOracles(g);

  // Snapshot reload drops soft-deleted slots and must preserve sparse-id hints.
  const ravel::Graph sparse = ravel::Graph::FromSnapshot(g.ToSnapshot()).value();
  (void)CheckAdvisorOracles(sparse);

  // Same relation IDs in a different snapshot insertion order are deterministic.
  ravel::GraphSnapshot reversed_snapshot = g.ToSnapshot();
  std::ranges::reverse(reversed_snapshot.relations);
  const ravel::Graph reversed = ravel::Graph::FromSnapshot(reversed_snapshot).value();
  EXPECT_EQ(ravel::FindCycleHints(g), ravel::FindCycleHints(reversed));

  // Extra relations of a symmetric type cannot change cycle hints.
  ravel::Graph with_symmetric = g;
  int symmetric_added = 0;
  for (int attempt = 0; attempt < 100 && symmetric_added < 30; ++attempt) {
    const std::vector<ravel::NodeId> current = LiveIdsOf(with_symmetric);
    const ravel::NodeId from = current[rng.Below(current.size())];
    const ravel::NodeId to = current[rng.Below(current.size())];
    if (!with_symmetric.ResolveRelationId(from, to, "rt3").has_value()) {
      with_symmetric.AddRelation(from, to, "rt3");
      ++symmetric_added;
    }
  }
  EXPECT_EQ(ravel::FindCycleHints(g), ravel::FindCycleHints(with_symmetric));
  return stats;
}

TEST(AdvisorProperty, RandomMutationsMatchStructuralAndDegreeOracles) {
  AdvisorStats total;
  for (std::uint32_t seed = 1; seed <= 20; ++seed) {
    total = total + RunAdvisorFuzz(seed * 7919U);
  }
  EXPECT_GT(total.cycle_hints, 0U);
  EXPECT_GT(total.restores_ok, 0U);
  EXPECT_GT(total.restores_rejected, 0U);
}

TEST(AdvisorProperty, RandomDagsStayAcyclicWithSymmetricNoise) {
  for (std::uint32_t seed = 1; seed <= 30; ++seed) {
    Rng rng(seed * 104729U);
    ravel::Graph g;
    AddTypes(g);
    const std::size_t count = 4 + rng.Below(20);
    for (std::size_t i = 0; i < count; ++i) {
      g.AddNode("n", "nt");
    }
    const std::vector<ravel::NodeId> ids = LiveIdsOf(g);
    for (int attempt = 0; attempt < 300; ++attempt) {
      std::size_t from = rng.Below(ids.size());
      std::size_t to = rng.Below(ids.size());
      const std::size_t type_index = rng.Below(3);
      const std::string type(type_index == 0 ? "rt" : type_index == 1 ? "rt2" : "rt3");
      if (type_index != 2) {
        if (from == to) {
          continue;
        }
        if (from > to) {
          std::swap(from, to);
        }
      }
      if (!g.ResolveRelationId(ids[from], ids[to], type).has_value()) {
        g.AddRelation(ids[from], ids[to], type);
      }
    }
    EXPECT_TRUE(ravel::FindCycleHints(g).empty()) << "seed " << seed;
    (void)CheckAdvisorOracles(g);
  }
}

}  // namespace
