// Тесты Controller (app layer). Observable surface: протокол команд
// (expected с кодом ошибки), файловые эффекты Open/Save/SaveAs и read-API
// (Nodes()/NodeTypeNames() — DTO NodeView). Проверяем это; состояние графа
// покрывают graph_test (ядро) и property_test (оракулы).
//
// Каждый файловый тест работает в отдельном временном каталоге и подчищает
// за собой. SaveAs атомарен (temp + rename) — его корректность проверяем
// косвенно: записанный файл должен читаться JsonStorage::Load.

#include "controller.hpp"

#include "storage.hpp"
#include "temp_dir.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <stdexcept>

#include <gtest/gtest.h>

namespace {

namespace fs = std::filesystem;

// Каталог уникален даже между процессами CTest, включая файлы .tmp от SaveAs.
class ControllerIoTest : public ::testing::Test {
 protected:
  ravel::tests::TempDir temp_dir_;
  fs::path good_path_ = temp_dir_.path() / "good.json";
  fs::path source_path_ = temp_dir_.path() / "source.json";
  fs::path rename_path_ = temp_dir_.path() / "rename_target";
};

// Готовит файл с графом, в котором есть онтология (тип "nt"): контроллеру
// нужен такой файл, чтобы команды добавления проходили успешно — своего
// API для AddNodeType у Controller нет (это намеренно: онтология в v1
// задаётся загруженным файлом).
void WriteGraphWithOntology(const fs::path& p) {
  ravel::Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, true);
  std::ofstream out(p, std::ios::binary);
  (void)ravel::storage::JsonStorage::Save({g.ToSnapshot(), {}}, out);
}

TEST_F(ControllerIoTest, OpenMissingFileReturnsNoPath) {
  ravel::app::Controller c;
  const auto res = c.Open(good_path_);
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error().kind, ravel::app::ControllerErrorCode::NoPath);
}

TEST_F(ControllerIoTest, OpenGarbageFileReturnsInvalidData) {
  {
    std::ofstream out(good_path_, std::ios::binary);
    out << "this is not json {{{";
  }
  ravel::app::Controller c;
  const auto res = c.Open(good_path_);
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error().kind, ravel::app::ControllerErrorCode::InvalidData);
  EXPECT_FALSE(res.error().issues.empty());
}

TEST(ControllerSession, FreshControllerHasNothingToUndo) {
  ravel::app::Controller c;
  const auto res = c.Undo();
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error(), ravel::app::CommandError::NothingToUndo);
}

TEST(ControllerSession, FreshControllerHasNothingToRedo) {
  ravel::app::Controller c;
  const auto res = c.Redo();
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error(), ravel::app::CommandError::NothingToRedo);
}

TEST(ControllerSession, SaveWithoutPathReturnsNoPath) {
  ravel::app::Controller c;
  const auto res = c.Save();
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error().kind, ravel::app::ControllerErrorCode::NoPath);
}

// Текущий контракт доменных проверок ядра — исключения (переход на
// expected зафиксирован в roadmap как направление, не как этот тест).
// Фиксируем поведение как регрессионную границу: ошибка не должна
// проглатываться и не должна портить сессию.
TEST(ControllerSession, AddNodeWithUnknownTypeThrowsThrough) {
  ravel::app::Controller c;
  EXPECT_THROW((void)c.AddNode("n", "missing"), ravel::DomainError);
  EXPECT_TRUE(c.Nodes().empty());
  EXPECT_TRUE(c.NodeTypeNames().empty());
  const auto undo = c.Undo();
  ASSERT_FALSE(undo.has_value());
  EXPECT_EQ(undo.error(), ravel::app::CommandError::NothingToUndo);
}

TEST_F(ControllerIoTest, SaveAsWritesFileReadableByStorage) {
  ravel::app::Controller c;
  const auto res = c.SaveAs(good_path_);
  ASSERT_TRUE(res.has_value()) << "error=" << (res ? -1 : static_cast<int>(res.error().kind));
  std::ifstream in(good_path_, std::ios::binary);
  ASSERT_TRUE(in.good()) << "SaveAs не оставил файла по целевому пути";
  // Атомарность косвенно: файл цел, читается и парсится.
  EXPECT_TRUE(ravel::storage::JsonStorage::Load(in).has_value());
}

TEST_F(ControllerIoTest, OpenThenSaveWithoutExplicitPath) {
  WriteGraphWithOntology(source_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(source_path_).has_value());
  // Save после Open использует путь, полученный из Open.
  ASSERT_TRUE(c.Save().has_value());
}

// Регрессия: Save() передаёт в SaveAs ссылку на s_.file_path.value() —
// самоприсваивание внутри (optional уничтожает значение до копирования)
// оставляло {nullptr, non-zero} wstring, падавшую в дебаг-куче при закрытии.
// Повторный Save + разрушение контроллера под отладочной кучей ловит баг.
TEST_F(ControllerIoTest, RepeatedSaveKeepsFilePathValid) {
  WriteGraphWithOntology(source_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(source_path_).has_value());
  ASSERT_TRUE(c.Save().has_value());
  ASSERT_TRUE(c.Save().has_value());
  ravel::app::Controller c2;
  ASSERT_TRUE(c2.Open(source_path_).has_value());
  ASSERT_TRUE(c2.Save().has_value());
}

TEST_F(ControllerIoTest, SaveAsToMissingDirectoryReturnsIoError) {
  ravel::app::Controller c;
  const fs::path no_such_dir = temp_dir_.path() / "no_such_dir" / "f.json";
  const auto res = c.SaveAs(no_such_dir);
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error().kind, ravel::app::ControllerErrorCode::IoError);
  std::error_code ec;
  ASSERT_FALSE(fs::exists(no_such_dir, ec));
}

TEST_F(ControllerIoTest, SaveAsSerializationFailureReturnsIoErrorAndRemovesTemp) {
  ravel::app::Controller c;
  // nlohmann::json строго проверяет UTF-8 при dump(): это детерминированно
  // загоняет SaveAs в catch без платформенных привилегий и моков файловой системы.
  ASSERT_TRUE(
      c.AddNodeType(std::string{"bad\xff"}, "#112233", ravel::Shape::rect, "#445566").has_value());

  const auto res = c.SaveAs(good_path_);
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error().kind, ravel::app::ControllerErrorCode::IoError);
  std::error_code ec;
  EXPECT_FALSE(fs::exists(good_path_, ec));
  EXPECT_FALSE(fs::exists(good_path_.string() + ".tmp", ec));
  // Неудачный SaveAs не должен запоминать целевой путь.
  const auto save_res = c.Save();
  ASSERT_FALSE(save_res.has_value());
  EXPECT_EQ(save_res.error().kind, ravel::app::ControllerErrorCode::NoPath);
}

TEST_F(ControllerIoTest, SaveAsRenameFailureReturnsIoErrorAndRemovesTemp) {
  ravel::app::Controller c;
  // Временный файл создаётся рядом, но rename файл -> существующий каталог
  // гарантированно завершается ошибкой и на Windows, и на POSIX.
  ASSERT_TRUE(fs::create_directory(rename_path_));

  const auto res = c.SaveAs(rename_path_);
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error().kind, ravel::app::ControllerErrorCode::IoError);
  std::error_code ec;
  EXPECT_TRUE(fs::is_directory(rename_path_, ec));
  EXPECT_FALSE(fs::exists(rename_path_.string() + ".tmp", ec));
  const auto save_res = c.Save();
  ASSERT_FALSE(save_res.has_value());
  EXPECT_EQ(save_res.error().kind, ravel::app::ControllerErrorCode::NoPath);
}

// Протокол команд поверх загруженной сессии: Execute → Undo → Redo →
// Undo, затем дно стека. Open сбрасывает летопись (свежая сессия — один
// undo после одного AddNode, второй — NothingToUndo).
TEST_F(ControllerIoTest, CommandFlowAfterOpen) {
  WriteGraphWithOntology(source_path_);
  ravel::app::Controller c;
  const auto open_res = c.Open(source_path_);
  ASSERT_TRUE(open_res.has_value())
      << "open error=" << (open_res ? -1 : static_cast<int>(open_res.error().kind));
  ASSERT_TRUE(c.AddNode("n", "nt").has_value());
  ASSERT_TRUE(c.AddRelation(0, 0, "rt").has_value());
  ASSERT_TRUE(c.Delete({}, {0}).has_value());
  ASSERT_TRUE(c.Undo().has_value());  // delete отменён
  ASSERT_TRUE(c.Undo().has_value());  // relation убран
  ASSERT_TRUE(c.Redo().has_value());  // relation восстановлен (restore-путь)
  ASSERT_TRUE(c.Undo().has_value());
  ASSERT_TRUE(c.Undo().has_value());  // AddNode убран
  const auto res = c.Undo();
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error(), ravel::app::CommandError::NothingToUndo);
}

// ---- read-API (NodeView / NodeTypeNames) ----

// Файл с двумя типами узлов; имена выбраны так, чтобы порядок ключей
// std::map был очевиден: "at" < "nt".
void WriteGraphWithTwoNodeTypes(const fs::path& p) {
  ravel::Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddNodeType("at", "#aabbcc", ravel::Shape::oval, "#ddeeff");
  std::ofstream out(p, std::ios::binary);
  (void)ravel::storage::JsonStorage::Save({g.ToSnapshot(), {}}, out);
}

TEST(ControllerReadApi, FreshControllerIsEmpty) {
  ravel::app::Controller c;
  EXPECT_TRUE(c.Nodes().empty());
  EXPECT_TRUE(c.NodeTypeNames().empty());
}

TEST(ControllerReadApi, HubHintsIsEmptyOnFreshController) {
  ravel::app::Controller c;
  EXPECT_TRUE(c.HubHints().empty());
}

TEST_F(ControllerIoTest, HubHintsReflectAddedRelations) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("hub", "nt").has_value());  // id 0
  for (int i = 0; i < 6; ++i) {
    ASSERT_TRUE(c.AddNode("leaf", "nt").has_value());
    ASSERT_TRUE(c.AddRelation(0, static_cast<ravel::NodeId>(i + 1), "rt").has_value());
  }
  // Плотная проекция: hints[id] = перелёт за порог (0 = не хаб).
  const std::vector<std::uint8_t> hints = c.HubHints();
  ASSERT_EQ(hints.size(), 7);
  EXPECT_EQ(hints[0], 1);  // перелёт за порог 6 — ровно 1
  EXPECT_EQ(hints[1], 0);  // листья не хабы
}

TEST_F(ControllerIoTest, HubHintsRecalculatedAfterUndo) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("hub", "nt").has_value());  // id 0
  for (int i = 0; i < 6; ++i) {
    ASSERT_TRUE(c.AddNode("leaf", "nt").has_value());
    ASSERT_TRUE(c.AddRelation(0, static_cast<ravel::NodeId>(i + 1), "rt").has_value());
  }
  ASSERT_EQ(c.HubHints()[0], 1);
  // Pull-канал: undo убрал последнее ребро — подсказка пересчитывается
  // при следующем запросе, без push-уведомлений (R12).
  ASSERT_TRUE(c.Undo().has_value());
  EXPECT_EQ(c.HubHints()[0], 0);
}

TEST_F(ControllerIoTest, NodeTypeNamesFromOntology) {
  WriteGraphWithTwoNodeTypes(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  std::vector<std::string> names = c.NodeTypeNames();
  ASSERT_EQ(names.size(), 2);
  EXPECT_EQ(names[0], "at");
  EXPECT_EQ(names[1], "nt");
}

TEST_F(ControllerIoTest, NodesMapsNodeAndResolvedTypeFields) {
  WriteGraphWithTwoNodeTypes(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());

  ASSERT_TRUE(c.AddNode("Title", "at", "Desc", 2.5).has_value());
  const std::vector<ravel::app::NodeView> nodes = c.Nodes();
  ASSERT_EQ(nodes.size(), 1);
  const ravel::app::NodeView& v = nodes.front();
  EXPECT_EQ(v.id, 0);
  EXPECT_EQ(v.title, "Title");
  EXPECT_EQ(v.description, "Desc");
  EXPECT_DOUBLE_EQ(v.size, 2.5);
  EXPECT_EQ(v.type, "at");
  EXPECT_EQ(v.color, "#AABBCC");
  EXPECT_EQ(v.shape, ravel::Shape::oval);
  EXPECT_EQ(v.frame_color, "#DDEEFF");
}

TEST_F(ControllerIoTest, AddNodeWithoutPositionGetsDefaultPlacement) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("n", "nt").has_value());

  const std::vector<ravel::app::NodeView> nodes = c.Nodes();
  ASSERT_EQ(nodes.size(), 1);
  EXPECT_EQ(nodes.front().position, (ravel::Position{0.0, 0.0}));
}

TEST_F(ControllerIoTest, AddNodeStoresExplicitPosition) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("n", "nt", "", 1, ravel::Position{3.5, -2.0}).has_value());

  const std::vector<ravel::app::NodeView> nodes = c.Nodes();
  ASSERT_EQ(nodes.size(), 1);
  EXPECT_DOUBLE_EQ(nodes.front().position.x, 3.5);
  EXPECT_DOUBLE_EQ(nodes.front().position.y, -2.0);
}

TEST_F(ControllerIoTest, NodesReturnsLiveNodesInAscendingIdOrder) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("A", "nt").has_value());
  ASSERT_TRUE(c.AddNode("B", "nt").has_value());
  ASSERT_TRUE(c.AddNode("C", "nt").has_value());

  const std::vector<ravel::app::NodeView> nodes = c.Nodes();
  ASSERT_EQ(nodes.size(), 3);
  EXPECT_EQ(nodes[0].id, 0);
  EXPECT_EQ(nodes[1].id, 1);
  EXPECT_EQ(nodes[2].id, 2);
}

TEST_F(ControllerIoTest, NodesFollowsDeleteAndUndo) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("A", "nt").has_value());
  ASSERT_TRUE(c.AddNode("B", "nt").has_value());

  ASSERT_TRUE(c.Delete({0}, {}).has_value());
  {
    const std::vector<ravel::app::NodeView> nodes = c.Nodes();
    ASSERT_EQ(nodes.size(), 1);
    EXPECT_EQ(nodes.front().id, 1);
  }
  ASSERT_TRUE(c.Undo().has_value());
  EXPECT_EQ(c.Nodes().size(), 2);
}

TEST_F(ControllerIoTest, MoveNodeUpdatesPositionVisibleViaNodes) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("n", "nt", "", 1, ravel::Position{1.0, 2.0}).has_value());

  ASSERT_TRUE(c.MoveNode(0, ravel::Position{5.0, -3.0}).has_value());
  const std::vector<ravel::app::NodeView> nodes = c.Nodes();
  ASSERT_EQ(nodes.size(), 1);
  EXPECT_EQ(nodes.front().position, (ravel::Position{5.0, -3.0}));
}

TEST_F(ControllerIoTest, MoveNodeUndoRedoRoundTrip) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("n", "nt", "", 1, ravel::Position{1.0, 2.0}).has_value());

  ASSERT_TRUE(c.MoveNode(0, ravel::Position{5.0, -3.0}).has_value());
  ASSERT_TRUE(c.Undo().has_value());
  {
    const std::vector<ravel::app::NodeView> nodes = c.Nodes();
    EXPECT_EQ(nodes.front().position, (ravel::Position{1.0, 2.0}));
  }
  ASSERT_TRUE(c.Redo().has_value());
  {
    const std::vector<ravel::app::NodeView> nodes = c.Nodes();
    EXPECT_EQ(nodes.front().position, (ravel::Position{5.0, -3.0}));
  }
}

TEST_F(ControllerIoTest, RelationsReturnsLiveRelationsInAscendingIdOrder) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("A", "nt").has_value());
  ASSERT_TRUE(c.AddNode("B", "nt").has_value());
  ASSERT_TRUE(c.AddNode("C", "nt").has_value());
  ASSERT_TRUE(c.AddRelation(0, 1, "rt").has_value());
  ASSERT_TRUE(c.AddRelation(1, 2, "rt").has_value());
  ASSERT_TRUE(c.AddRelation(2, 0, "rt").has_value());

  const std::vector<ravel::app::RelationView> relations = c.Relations();
  ASSERT_EQ(relations.size(), 3);
  EXPECT_EQ(relations[0].id, 0);
  EXPECT_EQ(relations[0].from, 0);
  EXPECT_EQ(relations[0].to, 1);
  EXPECT_EQ(relations[1].id, 1);
  EXPECT_EQ(relations[1].from, 1);
  EXPECT_EQ(relations[1].to, 2);
  EXPECT_EQ(relations[2].id, 2);
  EXPECT_EQ(relations[2].from, 2);
  EXPECT_EQ(relations[2].to, 0);
}

TEST_F(ControllerIoTest, FindRelationReturnsMatchAndNulloptForUnknownId) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("A", "nt").has_value());
  ASSERT_TRUE(c.AddNode("B", "nt").has_value());
  ASSERT_TRUE(c.AddRelation(0, 1, "rt", "why").has_value());

  const auto found = c.FindRelation(0);
  ASSERT_TRUE(found.has_value());
  EXPECT_EQ(found->from, 0);
  EXPECT_EQ(found->to, 1);
  EXPECT_EQ(found->description, "why");
  EXPECT_FALSE(c.FindRelation(42).has_value());
}

TEST_F(ControllerIoTest, CycleHintsCanBeMarkedAllowed) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("A", "nt").has_value());
  ASSERT_TRUE(c.AddNode("B", "nt").has_value());
  ASSERT_TRUE(c.AddNode("C", "nt").has_value());
  ASSERT_TRUE(c.AddRelation(0, 1, "rt").has_value());
  ASSERT_TRUE(c.AddRelation(1, 2, "rt").has_value());
  ASSERT_TRUE(c.AddRelation(2, 0, "rt").has_value());

  const auto hints = c.CycleHints();
  ASSERT_EQ(hints.size(), 1);
  // CycleHints returns canonical form: rotated to start from max relation id.
  EXPECT_EQ(hints.front(), (std::vector<ravel::RelationId>{2, 0, 1}));
  c.MarkCycleAllowed(hints.front());
  EXPECT_TRUE(c.CycleHints().empty());
}

// SaveAs must not persist stale marks that its own Open (strict FromCycles) rejects,
// even when CycleHints/FilterHints never ran between Delete and SaveAs.
TEST_F(ControllerIoTest, DeleteThenSaveAsWithoutCycleHintsRoundTripsOnlyActiveMarks) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("A", "nt").has_value());
  ASSERT_TRUE(c.AddNode("B", "nt").has_value());
  ASSERT_TRUE(c.AddNode("C", "nt").has_value());
  ASSERT_TRUE(c.AddRelation(0, 1, "rt").has_value());  // id 0
  ASSERT_TRUE(c.AddRelation(1, 2, "rt").has_value());  // id 1
  ASSERT_TRUE(c.AddRelation(2, 0, "rt").has_value());  // id 2
  ASSERT_TRUE(c.AddRelation(0, 0, "rt").has_value());  // id 3: self-loop, second mark

  c.MarkCycleAllowed({2, 0, 1});
  c.MarkCycleAllowed({3});
  ASSERT_TRUE(c.Delete({}, {2}).has_value());  // break first cycle; no CycleHints call
  ASSERT_TRUE(c.SaveAs(source_path_).has_value());

  {
    std::ifstream in(source_path_, std::ios::binary);
    const auto doc = ravel::storage::JsonStorage::Load(in);
    ASSERT_TRUE(doc.has_value());
    EXPECT_EQ(doc->allowed_cycles, (std::vector<std::vector<ravel::RelationId>>{{3}}));
  }
  ravel::app::Controller reopened;
  EXPECT_TRUE(reopened.Open(source_path_).has_value());
}

ravel::Graph MakeControllerTriangleGraph() {
  ravel::Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, true);
  g.AddNode("A", "nt");
  g.AddNode("B", "nt");
  g.AddNode("C", "nt");
  g.AddRelation(0, 1, "rt");
  g.AddRelation(1, 2, "rt");
  g.AddRelation(2, 0, "rt");
  return g;
}

TEST_F(ControllerIoTest, OpenCanonicalizesValidAllowedCycles) {
  const ravel::Graph g = MakeControllerTriangleGraph();
  {
    std::ofstream out(good_path_, std::ios::binary);
    (void)ravel::storage::JsonStorage::Save({g.ToSnapshot(), {{1, 2, 0}}}, out);
  }

  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  const fs::path resaved = temp_dir_.path() / "resaved.json";
  ASSERT_TRUE(c.SaveAs(resaved).has_value());
  std::ifstream in(resaved, std::ios::binary);
  const auto doc = ravel::storage::JsonStorage::Load(in);
  ASSERT_TRUE(doc.has_value());
  EXPECT_EQ(doc->allowed_cycles, (std::vector<std::vector<ravel::RelationId>>{{2, 0, 1}}));
}

TEST_F(ControllerIoTest, OpenRejectsStaleOrBrokenAllowedCyclesWithInvalidData) {
  const ravel::Graph g = MakeControllerTriangleGraph();
  for (const auto& allowed : std::vector<std::vector<std::vector<ravel::RelationId>>>{
           {{7, 8}},                // несуществующие id рёбер
           {{0, 1}},                // живые id, но путь не замкнут
           {{0, 1, 2}, {99}},       // одна живая пометка не спасает испорченную соседнюю
           {{}},                    // пустой цикл
           {{0, 1, 2}, {2, 0, 1}},  // дубль цикла в другом циклическом сдвиге
           {{0, 1, 2}, {0, 1, 2}},  // точный дубль цикла
       }) {
    {
      std::ofstream out(good_path_, std::ios::binary);
      (void)ravel::storage::JsonStorage::Save({g.ToSnapshot(), allowed}, out);
    }
    ravel::app::Controller c;
    const auto res = c.Open(good_path_);
    ASSERT_FALSE(res.has_value()) << "expected Open failure for invalid allowed_cycles";
    EXPECT_EQ(res.error().kind, ravel::app::ControllerErrorCode::InvalidData);
    EXPECT_FALSE(res.error().issues.empty());
  }
}

TEST_F(ControllerIoTest, RelationsFollowsDeleteAndUndo) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("A", "nt").has_value());
  ASSERT_TRUE(c.AddNode("B", "nt").has_value());
  ASSERT_TRUE(c.AddNode("C", "nt").has_value());
  ASSERT_TRUE(c.AddRelation(0, 1, "rt").has_value());
  ASSERT_TRUE(c.AddRelation(1, 2, "rt").has_value());
  ASSERT_TRUE(c.AddRelation(2, 0, "rt").has_value());

  ASSERT_TRUE(c.Delete({}, {1}).has_value());
  {
    const std::vector<ravel::app::RelationView> relations = c.Relations();
    ASSERT_EQ(relations.size(), 2);
    EXPECT_EQ(relations.front().id, 0);
    EXPECT_EQ(relations.back().id, 2);
  }
  ASSERT_TRUE(c.Undo().has_value());
  EXPECT_EQ(c.Relations().size(), 3);
}

TEST_F(ControllerIoTest, DeleteMixedSelectionIsOneUndoStep) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("A", "nt").has_value());
  ASSERT_TRUE(c.AddNode("B", "nt").has_value());
  ASSERT_TRUE(c.AddNode("C", "nt").has_value());
  ASSERT_TRUE(c.AddRelation(0, 1, "rt").has_value());  // id 0: touches node 1
  ASSERT_TRUE(c.AddRelation(1, 2, "rt").has_value());  // id 1: touches node 1
  ASSERT_TRUE(c.AddRelation(2, 0, "rt").has_value());  // id 2: survives node 1

  // Selection: node 1 (cascade takes edges 0 and 1) + explicit edge 2,
  // whose endpoints survive on their own.
  ASSERT_TRUE(c.Delete({1}, {2}).has_value());
  EXPECT_EQ(c.Nodes().size(), 2);
  EXPECT_EQ(c.Relations().size(), 0);

  // The regression this guards: one Ctrl+Z must restore nodes AND edges —
  // not «nodes first, edges on the second undo».
  ASSERT_TRUE(c.Undo().has_value());
  EXPECT_EQ(c.Nodes().size(), 3);
  EXPECT_EQ(c.Relations().size(), 3);

  ASSERT_TRUE(c.Redo().has_value());
  EXPECT_EQ(c.Nodes().size(), 2);
  EXPECT_EQ(c.Relations().size(), 0);
}

TEST_F(ControllerIoTest, DeleteDeadIdThrowsDomainError) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("A", "nt").has_value());

  // Contract as it stands: core validates and throws, the command does not
  // translate it into CommandError.
  // UI must only send live ids.
  EXPECT_THROW((void)c.Delete({42}, {}), ravel::DomainError);
  ASSERT_EQ(c.Nodes().size(), 1);
  EXPECT_EQ(c.Nodes().front().title, "A");
  ASSERT_TRUE(c.Undo().has_value());  // единственный undoable-шаг — AddNode
  EXPECT_TRUE(c.Nodes().empty());
}

TEST_F(ControllerIoTest, ChangeNodeUpdatesFieldsVisibleViaNodes) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("n", "nt", "", 1).has_value());

  ASSERT_TRUE(c.ChangeNode(0, "renamed", "nt", "details", 2).has_value());
  const std::vector<ravel::app::NodeView> nodes = c.Nodes();
  ASSERT_EQ(nodes.size(), 1);
  EXPECT_EQ(nodes.front().title, "renamed");
  EXPECT_EQ(nodes.front().description, "details");
  EXPECT_EQ(nodes.front().size, 2);
}

TEST_F(ControllerIoTest, ChangeNodeNoOpDoesNotAddUndoStep) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("n", "nt", "details", 2).has_value());

  ASSERT_TRUE(c.ChangeNode(0, "n", "nt", "details", 2).has_value());
  ASSERT_TRUE(c.Undo().has_value());
  EXPECT_TRUE(c.Nodes().empty());
}

// Style fields of NodeView are derived from the node's type, so a type
// change must be observable through the read-API with the new style —
// this is exactly what a canvas resync will rely on.
TEST_F(ControllerIoTest, ChangeNodeTypeChangeResolvesNewStyle) {
  {
    ravel::Graph g;
    g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
    g.AddNodeType("nt2", "#AABBCC", ravel::Shape::oval, "#DDEEFF");
    std::ofstream out(good_path_, std::ios::binary);
    (void)ravel::storage::JsonStorage::Save({g.ToSnapshot(), {}}, out);
  }
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("n", "nt").has_value());
  EXPECT_EQ(c.Nodes().front().color, "#112233");

  ASSERT_TRUE(c.ChangeNode(0, "n", "nt2", "", 1).has_value());
  const std::vector<ravel::app::NodeView> nodes = c.Nodes();
  ASSERT_EQ(nodes.size(), 1);
  EXPECT_EQ(nodes.front().type, "nt2");
  EXPECT_EQ(nodes.front().color, "#AABBCC");
  EXPECT_EQ(nodes.front().shape, ravel::Shape::oval);
  EXPECT_EQ(nodes.front().frame_color, "#DDEEFF");
}

TEST_F(ControllerIoTest, ChangeNodeUndoRedoRoundTrip) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("n", "nt", "old", 1).has_value());

  ASSERT_TRUE(c.ChangeNode(0, "renamed", "nt", "new", 3).has_value());
  ASSERT_TRUE(c.Undo().has_value());
  {
    const std::vector<ravel::app::NodeView> nodes = c.Nodes();
    ASSERT_EQ(nodes.size(), 1);
    EXPECT_EQ(nodes.front().title, "n");
    EXPECT_EQ(nodes.front().description, "old");
    EXPECT_EQ(nodes.front().size, 1);
  }
  ASSERT_TRUE(c.Redo().has_value());
  {
    const std::vector<ravel::app::NodeView> nodes = c.Nodes();
    ASSERT_EQ(nodes.size(), 1);
    EXPECT_EQ(nodes.front().title, "renamed");
    EXPECT_EQ(nodes.front().description, "new");
    EXPECT_EQ(nodes.front().size, 3);
  }
}

// Current contract of domain validation — exceptions (the expected-based
// rewrite is recorded in roadmap as a direction). Regression boundary:
// an invalid Change must throw, not corrupt the session.
TEST_F(ControllerIoTest, ChangeNodeUnknownTypeThrowsThrough) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("n", "nt").has_value());
  EXPECT_THROW((void)c.ChangeNode(0, "n", "missing", "", 1), ravel::DomainError);
  // Failed command must not have touched the node nor been pushed: the only
  // undoable step left is AddNode, and Undo removing the node proves it.
  EXPECT_EQ(c.Nodes().front().type, "nt");
  ASSERT_TRUE(c.Undo().has_value());
  EXPECT_TRUE(c.Nodes().empty());
}

TEST_F(ControllerIoTest, ChangeNodeUnknownIdThrowsThrough) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  EXPECT_THROW((void)c.ChangeNode(42, "n", "nt", "", 1), ravel::DomainError);
  EXPECT_TRUE(c.Nodes().empty());
  const auto undo = c.Undo();
  ASSERT_FALSE(undo.has_value());
  EXPECT_EQ(undo.error(), ravel::app::CommandError::NothingToUndo);
}

TEST_F(ControllerIoTest, ChangeRelationUpdatesTypeAndDescriptionVisibleViaRelations) {
  {
    ravel::Graph g;
    g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
    g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, true);
    g.AddRelationType("rt2", "#AABBCC", ravel::Arrow::dashed, true, false);
    std::ofstream out(good_path_, std::ios::binary);
    (void)ravel::storage::JsonStorage::Save({g.ToSnapshot(), {}}, out);
  }
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("A", "nt").has_value());
  ASSERT_TRUE(c.AddNode("B", "nt").has_value());
  ASSERT_TRUE(c.AddRelation(0, 1, "rt").has_value());

  ASSERT_TRUE(c.ChangeRelation(0, "rt2", "why").has_value());
  const std::vector<ravel::app::RelationView> relations = c.Relations();
  ASSERT_EQ(relations.size(), 1);
  const ravel::app::RelationView& rel = relations.front();
  EXPECT_EQ(rel.type, "rt2");
  EXPECT_EQ(rel.description, "why");
  EXPECT_EQ(rel.color, "#AABBCC");
  EXPECT_EQ(rel.arrow, ravel::Arrow::dashed);
  EXPECT_TRUE(rel.symmetric);
  // Endpoints are immutable — ChangeRelation must not touch them.
  EXPECT_EQ(rel.from, 0);
  EXPECT_EQ(rel.to, 1);
}

TEST_F(ControllerIoTest, ChangeRelationUndoRestoresPreviousType) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("A", "nt").has_value());
  ASSERT_TRUE(c.AddNode("B", "nt").has_value());
  ASSERT_TRUE(c.AddRelation(0, 1, "rt").has_value());

  ASSERT_TRUE(c.ChangeRelation(0, "rt", "why").has_value());
  ASSERT_TRUE(c.Undo().has_value());
  const std::vector<ravel::app::RelationView> relations = c.Relations();
  ASSERT_EQ(relations.size(), 1);
  EXPECT_EQ(relations.front().type, "rt");
  EXPECT_EQ(relations.front().description, "");
}

TEST_F(ControllerIoTest, ChangeRelationNoOpDoesNotAddUndoStep) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("A", "nt").has_value());
  ASSERT_TRUE(c.AddNode("B", "nt").has_value());
  ASSERT_TRUE(c.AddRelation(0, 1, "rt", "why").has_value());

  ASSERT_TRUE(c.ChangeRelation(0, "rt", "why").has_value());
  ASSERT_TRUE(c.Undo().has_value());
  EXPECT_TRUE(c.Relations().empty());
}

TEST_F(ControllerIoTest, ChangeRelationUnknownTypeThrowsThrough) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("A", "nt").has_value());
  ASSERT_TRUE(c.AddNode("B", "nt").has_value());
  ASSERT_TRUE(c.AddRelation(0, 1, "rt", "why").has_value());
  EXPECT_THROW((void)c.ChangeRelation(0, "missing", "changed"), ravel::DomainError);
  ASSERT_EQ(c.Relations().size(), 1);
  EXPECT_EQ(c.Relations().front().type, "rt");
  EXPECT_EQ(c.Relations().front().description, "why");
  ASSERT_TRUE(c.Undo().has_value());  // единственный undoable-шаг — AddRelation
  EXPECT_TRUE(c.Relations().empty());
}

}  // namespace

TEST_F(ControllerIoTest, MoveAndReadApisCoverTypeAndRelationViews) {
  WriteGraphWithOntology(good_path_);
  ravel::app::Controller c;
  ASSERT_TRUE(c.Open(good_path_).has_value());
  ASSERT_TRUE(c.AddNode("a", "nt").has_value());
  ASSERT_TRUE(c.AddNode("b", "nt").has_value());
  ASSERT_TRUE(c.AddRelation(0, 1, "rt").has_value());

  const auto nt = c.NodeTypeNames();
  ASSERT_EQ(nt.size(), 1u);
  EXPECT_EQ(nt[0], "nt");
  const auto rt = c.RelationTypeNames();
  ASSERT_EQ(rt.size(), 1u);
  EXPECT_EQ(rt[0], "rt");
  EXPECT_EQ(c.Nodes().size(), 2u);
  EXPECT_EQ(c.Relations().size(), 1u);
  EXPECT_TRUE(c.FindNode(0).has_value());
  EXPECT_FALSE(c.FindNode(99).has_value());
  EXPECT_TRUE(c.FindRelation(0).has_value());
  EXPECT_FALSE(c.FindRelation(99).has_value());

  ravel::app::Controller moved(std::move(c));
  EXPECT_EQ(moved.Nodes().size(), 2u);
  ravel::app::Controller assigned;
  assigned = std::move(moved);
  EXPECT_EQ(assigned.Relations().size(), 1u);
}
