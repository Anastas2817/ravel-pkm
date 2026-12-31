// Порт IDocumentStore: Fake для сценариев сессии, JsonFileDocumentStore — на диске.

#include "document_store.hpp"

#include "controller.hpp"
#include "temp_dir.hpp"

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

namespace fs = std::filesystem;

namespace {

ravel::storage::FileDoc MakeFileDoc(int nodes_count = 2) {
  ravel::Graph g;
  g.AddNodeType("nt", "#112233", ravel::Shape::rect, "#445566");
  g.AddRelationType("rt", "#112233", ravel::Arrow::solid, false, true);
  for (int i = 0; i < nodes_count; ++i) {
    g.AddNode("n" + std::to_string(i), "nt");
  }
  if (nodes_count >= 2) {
    g.AddRelation(0, 1, "rt");
  }
  return {.snapshot = g.ToSnapshot(), .allowed_cycles = {}};
}

class FakeDocumentStore final : public ravel::app::IDocumentStore {
 public:
  std::map<fs::path, ravel::storage::FileDoc> files;
  std::vector<fs::path> save_calls;
  std::optional<ravel::app::StoreError> load_error;
  std::optional<ravel::app::StoreError> save_error;

  std::expected<ravel::storage::FileDoc, ravel::app::StoreError> Load(
      const fs::path& path) override {
    if (load_error) {
      return std::unexpected(*load_error);
    }
    const auto it = files.find(path);
    if (it == files.end()) {
      return std::unexpected(ravel::app::StoreError::NotFound);
    }
    return it->second;
  }

  std::expected<void, ravel::app::StoreError> SaveAtomic(
      const fs::path& path, const ravel::storage::FileDoc& doc) override {
    save_calls.push_back(path);
    if (save_error) {
      return std::unexpected(*save_error);
    }
    // Модель атомарной публикации: содержимое меняется только при успехе.
    files[path] = doc;
    return {};
  }
};

TEST(FakeDocumentStoreController, OpenMissingInFakeReturnsNoPath) {
  auto fake = std::make_unique<FakeDocumentStore>();
  FakeDocumentStore* raw = fake.get();
  ravel::app::Controller c(std::move(fake));

  const auto res = c.Open(fs::path{"missing.json"});
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error(), ravel::app::ControllerError::NoPath);
  EXPECT_TRUE(raw->save_calls.empty());
}

TEST(FakeDocumentStoreController, OpenLoadFailureKeepsCurrentSessionUntouched) {
  auto fake = std::make_unique<FakeDocumentStore>();
  FakeDocumentStore* raw = fake.get();
  const fs::path first{"first.json"};
  const fs::path second{"second.json"};
  raw->files[first] = MakeFileDoc(1);
  raw->files[second] = MakeFileDoc(3);

  ravel::app::Controller c(std::move(fake));
  ASSERT_TRUE(c.Open(first).has_value());
  ASSERT_TRUE(c.AddNode("extra", "nt").has_value());
  ASSERT_EQ(c.Nodes().size(), 2u);

  raw->load_error = ravel::app::StoreError::LoadFailed;
  const auto res = c.Open(second);
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error(), ravel::app::ControllerError::IoError);
  EXPECT_EQ(c.Nodes().size(), 2u);
  ASSERT_TRUE(c.Undo().has_value());  // летопись прежней сессии не сброшена
  EXPECT_EQ(c.Nodes().size(), 1u);
}

TEST(FakeDocumentStoreController, SaveWithoutPathDoesNotCallStore) {
  auto fake = std::make_unique<FakeDocumentStore>();
  FakeDocumentStore* raw = fake.get();
  ravel::app::Controller c(std::move(fake));

  const auto res = c.Save();
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error(), ravel::app::ControllerError::NoPath);
  EXPECT_TRUE(raw->save_calls.empty());
}

TEST(FakeDocumentStoreController, SaveAsFailureKeepsOldSessionPathAndStoreUnchanged) {
  auto fake = std::make_unique<FakeDocumentStore>();
  FakeDocumentStore* fake_ptr = fake.get();
  const fs::path p1{"one.json"};
  const fs::path p2{"two.json"};
  fake_ptr->files[p1] = MakeFileDoc(1);

  ravel::app::Controller c(std::move(fake));
  ASSERT_TRUE(c.Open(p1).has_value());
  ASSERT_TRUE(c.AddNode("local", "nt").has_value());

  fake_ptr->save_error = ravel::app::StoreError::SaveFailed;
  const auto failed = c.SaveAs(p2);
  ASSERT_FALSE(failed.has_value());
  EXPECT_EQ(failed.error(), ravel::app::ControllerError::IoError);
  EXPECT_FALSE(fake_ptr->files.contains(p2));

  // Обычный Save идёт по старому file_path (p1), а не по провалившемуся p2.
  fake_ptr->save_error.reset();
  ASSERT_TRUE(c.Save().has_value());
  ASSERT_FALSE(fake_ptr->save_calls.empty());
  EXPECT_EQ(fake_ptr->save_calls.back(), p1);
  EXPECT_EQ(fake_ptr->files.at(p1).snapshot.nodes.size(), 2u);
}

TEST(FakeDocumentStoreController, DomainFailureInFromSnapshotKeepsSessionAndUndo) {
  auto fake = std::make_unique<FakeDocumentStore>();
  FakeDocumentStore* fake_ptr = fake.get();
  const fs::path good{"good.json"};
  const fs::path domain_bad{"bad_domain.json"};
  fake_ptr->files[good] = MakeFileDoc(1);
  auto bad_doc = MakeFileDoc(2);
  bad_doc.snapshot.nodes.front().type = "missing_type";
  fake_ptr->files[domain_bad] = std::move(bad_doc);

  ravel::app::Controller c(std::move(fake));
  ASSERT_TRUE(c.Open(good).has_value());

  const auto res = c.Open(domain_bad);
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error(), ravel::app::ControllerError::DomainError);
  ASSERT_EQ(c.Nodes().size(), 1u);
}

TEST(JsonFileDocumentStoreTest, SaveAndLoadRoundTripOnDisk) {
  ravel::tests::TempDir dir;
  const fs::path p = dir.path() / "doc.json";
  ravel::app::JsonFileDocumentStore store;
  const auto doc = MakeFileDoc(4);

  ASSERT_TRUE(store.SaveAtomic(p, doc).has_value());
  const auto loaded = store.Load(p);
  ASSERT_TRUE(loaded.has_value());

  const auto g1 = ravel::Graph::FromSnapshot(doc.snapshot);
  const auto g2 = ravel::Graph::FromSnapshot(loaded->snapshot);
  ASSERT_TRUE(g1.has_value());
  ASSERT_TRUE(g2.has_value());
  EXPECT_TRUE(g1->SessionEqual(*g2));
  EXPECT_EQ(loaded->allowed_cycles, doc.allowed_cycles);
  EXPECT_FALSE(fs::exists(p.string() + ".tmp"));
}

TEST(JsonFileDocumentStoreTest, OverwriteReplacesLongerFileCleanly) {
  ravel::tests::TempDir dir;
  const fs::path p = dir.path() / "doc.json";
  ravel::app::JsonFileDocumentStore store;

  ASSERT_TRUE(store.SaveAtomic(p, MakeFileDoc(10)).has_value());
  ASSERT_TRUE(store.SaveAtomic(p, MakeFileDoc(1)).has_value());

  const auto loaded = store.Load(p);
  ASSERT_TRUE(loaded.has_value());
  EXPECT_EQ(loaded->snapshot.nodes.size(), 1u);
  EXPECT_FALSE(fs::exists(p.string() + ".tmp"));
}

TEST(JsonFileDocumentStoreTest, MissingParentDirectoryFailsWithoutCreatingFiles) {
  ravel::tests::TempDir dir;
  const fs::path target = dir.path() / "no_such_dir" / "doc.json";
  ravel::app::JsonFileDocumentStore store;

  const auto res = store.SaveAtomic(target, MakeFileDoc(1));
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error(), ravel::app::StoreError::SaveFailed);
  EXPECT_FALSE(fs::exists(target));
  EXPECT_FALSE(fs::exists(target.string() + ".tmp"));
}

TEST(JsonFileDocumentStoreTest, RenameToExistingDirectoryFailsAndRemovesTemp) {
  ravel::tests::TempDir dir;
  const fs::path target = dir.path() / "existing_dir";
  ASSERT_TRUE(fs::create_directory(target));
  ravel::app::JsonFileDocumentStore store;

  const auto res = store.SaveAtomic(target, MakeFileDoc(1));
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error(), ravel::app::StoreError::SaveFailed);
  EXPECT_TRUE(fs::is_directory(target));
  EXPECT_FALSE(fs::exists(target.string() + ".tmp"));
}

TEST(JsonFileDocumentStoreTest, InvalidUtf8FailsWithoutLeavingTargetOrTemp) {
  ravel::tests::TempDir dir;
  const fs::path p = dir.path() / "bad_utf8.json";
  ravel::app::JsonFileDocumentStore store;
  auto doc = MakeFileDoc(1);
  doc.snapshot.nodes.front().title = std::string{static_cast<char>(0xFF), static_cast<char>(0xFE)};

  const auto res = store.SaveAtomic(p, doc);
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error(), ravel::app::StoreError::SaveFailed);
  EXPECT_FALSE(fs::exists(p));
  EXPECT_FALSE(fs::exists(p.string() + ".tmp"));
}

}  // namespace
