#include "allowed_cycles.hpp"
#include "command.hpp"
#include "document_store.hpp"
#include "graph.hpp"
#include "issue_mapping.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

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

TEST(IssueMapping, MapsAllStorageCodesAndUnknownFallback) {
  using Code = ravel::storage::StorageErrorCode;
  const std::vector<Code> codes = {
      Code::NonObject,        Code::UnknownKey,  Code::NonArray,
      Code::WrongFieldType,   Code::MissingKey,  Code::InvalidFormatVersion,
      Code::RepeatedTypeName, Code::ParseError,  Code::OutputFailed,
      Code::InvalidUTF8,      Code::InputFailed, static_cast<Code>(255)};
  std::vector<ravel::storage::StorageError> in;
  for (const Code c : codes) {
    in.push_back({c, "ctx", {std::uint64_t{7}, std::string("arg")}});
  }
  const auto out = ravel::app::MapStorageIssues(in);
  ASSERT_EQ(out.size(), codes.size());
  const std::vector<ravel::app::IssueCode> expected = {
      ravel::app::IssueCode::NonObject,        ravel::app::IssueCode::UnknownKey,
      ravel::app::IssueCode::NonArray,         ravel::app::IssueCode::WrongFieldType,
      ravel::app::IssueCode::MissingKey,       ravel::app::IssueCode::InvalidFormatVersion,
      ravel::app::IssueCode::RepeatedTypeName, ravel::app::IssueCode::ParseError,
      ravel::app::IssueCode::OutputFailed,     ravel::app::IssueCode::InvalidUTF8,
      ravel::app::IssueCode::InputFailed,      ravel::app::IssueCode::Unknown};
  for (std::size_t i = 0; i < expected.size(); ++i) {
    EXPECT_EQ(out[i].code, expected[i]) << "index " << i;
    ASSERT_EQ(out[i].args.size(), 2u);
    EXPECT_EQ(std::get<std::uint64_t>(out[i].args[0]), 7u);
    EXPECT_EQ(std::get<std::string>(out[i].args[1]), "arg");
  }
  EXPECT_TRUE(ravel::app::MapStorageIssues({}).empty());
}

TEST(IssueMapping, MapsSnapshotOntologyInsertAndCycleCodes) {
  using OCode = ravel::OntologyErrorCode;
  using ICode = ravel::InsertErrorCode;
  ravel::GraphFromSnapshotError in;
  const std::vector<OCode> ocodes = {OCode::NameAlreadyExists,     OCode::InvalidColor,
                                     OCode::InvalidShape,          OCode::InvalidArrow,
                                     OCode::VisuallyIdenticalNode, OCode::VisuallyIdenticalRelation,
                                     static_cast<OCode>(255)};
  for (const OCode c : ocodes) {
    in.ontology.push_back({c, "octx", {std::string("name"), std::uint64_t{1}}});
  }
  const std::vector<ICode> icodes = {ICode::IdOutOfRange,      ICode::IdAlreadyInUse,
                                     ICode::UnknownType,       ICode::InvalidSize,
                                     ICode::InvalidPosition,   ICode::UnknownEndpoint,
                                     ICode::DuplicateRelation, static_cast<ICode>(255)};
  for (const ICode c : icodes) {
    in.insert.push_back({c, "ictx", {std::uint64_t{2}, 1.5, std::string("t")}});
  }
  // One error with empty args covers zero-iteration arg conversion.
  in.insert.front().args.clear();

  const auto out = ravel::app::MapSnapshotIssues(in);
  ASSERT_EQ(out.size(), ocodes.size() + icodes.size());
  EXPECT_EQ(out[0].code, ravel::app::IssueCode::NameAlreadyExists);
  EXPECT_EQ(out[1].code, ravel::app::IssueCode::InvalidColor);
  EXPECT_EQ(out[2].code, ravel::app::IssueCode::InvalidShape);
  EXPECT_EQ(out[3].code, ravel::app::IssueCode::InvalidArrow);
  EXPECT_EQ(out[4].code, ravel::app::IssueCode::VisuallyIdenticalNode);
  EXPECT_EQ(out[5].code, ravel::app::IssueCode::VisuallyIdenticalRelation);
  EXPECT_EQ(out[6].code, ravel::app::IssueCode::Unknown);
  EXPECT_EQ(out[7].code, ravel::app::IssueCode::IdOutOfRange);
  EXPECT_TRUE(out[7].args.empty());
  EXPECT_EQ(out[8].code, ravel::app::IssueCode::IdAlreadyInUse);
  EXPECT_EQ(out[9].code, ravel::app::IssueCode::UnknownType);
  EXPECT_EQ(out[10].code, ravel::app::IssueCode::InvalidSize);
  EXPECT_EQ(out[11].code, ravel::app::IssueCode::InvalidPosition);
  EXPECT_EQ(out[12].code, ravel::app::IssueCode::UnknownEndpoint);
  EXPECT_EQ(out[13].code, ravel::app::IssueCode::DuplicateRelation);
  EXPECT_EQ(out[14].code, ravel::app::IssueCode::Unknown);
  ASSERT_EQ(out[8].args.size(), 3u);
  EXPECT_EQ(std::get<std::uint64_t>(out[8].args[0]), 2u);
  EXPECT_DOUBLE_EQ(std::get<double>(out[8].args[1]), 1.5);
  EXPECT_EQ(std::get<std::string>(out[8].args[2]), "t");
}

TEST(IssueMapping, StoreErrorsMapAllKindsAndLoadFailedTernary) {
  using SE = ravel::storage::StorageErrorCode;
  const std::vector<ravel::storage::StorageError> detail = {
      {SE::ParseError, "parse", {std::string("bad token")}}};
  struct LoadCase {
    ravel::app::StoreError kind;
    bool with_errors;
    ravel::app::ControllerErrorCode expected;
  };
  const std::vector<LoadCase> load_cases = {
      {ravel::app::StoreError::NotFound, false, ravel::app::ControllerErrorCode::NoPath},
      {ravel::app::StoreError::PermissionDenied, false,
       ravel::app::ControllerErrorCode::PermissionDenied},
      {ravel::app::StoreError::LoadFailed, false, ravel::app::ControllerErrorCode::IoError},
      {ravel::app::StoreError::LoadFailed, true, ravel::app::ControllerErrorCode::InvalidData},
      {ravel::app::StoreError::SaveFailed, false, ravel::app::ControllerErrorCode::IoError}};
  for (const auto& lc : load_cases) {
    const ravel::app::StoreErrorInfo se{
        lc.kind, lc.with_errors ? detail : std::vector<ravel::storage::StorageError>{}};
    const auto res = ravel::app::MapLoadStoreError(se);
    EXPECT_EQ(res.kind, lc.expected);
    EXPECT_EQ(res.issues.size(), lc.with_errors ? 1u : 0u);
  }

  const std::vector<ravel::app::StoreError> save_kinds = {
      ravel::app::StoreError::PermissionDenied, ravel::app::StoreError::NotFound,
      ravel::app::StoreError::LoadFailed, ravel::app::StoreError::SaveFailed};
  for (const auto kind : save_kinds) {
    const auto res = ravel::app::MapSaveStoreError(ravel::app::StoreErrorInfo{kind, detail});
    const auto expected = kind == ravel::app::StoreError::PermissionDenied
                              ? ravel::app::ControllerErrorCode::PermissionDenied
                              : ravel::app::ControllerErrorCode::IoError;
    EXPECT_EQ(res.kind, expected);
    ASSERT_EQ(res.issues.size(), 1u);
    EXPECT_EQ(res.issues[0].code, ravel::app::IssueCode::ParseError);
  }

  const auto cycles = ravel::app::MapCycleIssues({
      {ravel::AllowedCycleErrorCode::InvalidCycle, "bad", {1, 2}},
      {ravel::AllowedCycleErrorCode::DuplicateCycle, "dup", {3}},
  });
  ASSERT_EQ(cycles.size(), 2u);
  EXPECT_EQ(cycles[0].code, ravel::app::IssueCode::InvalidCycle);
  EXPECT_EQ(cycles[1].code, ravel::app::IssueCode::DuplicateCycle);
  ASSERT_EQ(cycles[0].args.size(), 1u);
  EXPECT_EQ(std::get<std::vector<std::uint64_t>>(cycles[0].args[0]),
            (std::vector<std::uint64_t>{1, 2}));
}
