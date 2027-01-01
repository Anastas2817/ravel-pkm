#include "issue_mapping.hpp"

#include "allowed_cycles.hpp"
#include "document_store.hpp"
#include "graph.hpp"

namespace ravel::app {
namespace {

IssueCode MapCode(ravel::storage::StorageErrorCode c) {
  switch (c) {
    case ravel::storage::StorageErrorCode::NonObject:
      return IssueCode::NonObject;
    case ravel::storage::StorageErrorCode::UnknownKey:
      return IssueCode::UnknownKey;
    case ravel::storage::StorageErrorCode::NonArray:
      return IssueCode::NonArray;
    case ravel::storage::StorageErrorCode::WrongFieldType:
      return IssueCode::WrongFieldType;
    case ravel::storage::StorageErrorCode::MissingKey:
      return IssueCode::MissingKey;
    case ravel::storage::StorageErrorCode::InvalidFormatVersion:
      return IssueCode::InvalidFormatVersion;
    case ravel::storage::StorageErrorCode::RepeatedTypeName:
      return IssueCode::RepeatedTypeName;
    case ravel::storage::StorageErrorCode::ParseError:
      return IssueCode::ParseError;
    case ravel::storage::StorageErrorCode::OutputFailed:
      return IssueCode::OutputFailed;
    case ravel::storage::StorageErrorCode::InvalidUTF8:
      return IssueCode::InvalidUTF8;
    case ravel::storage::StorageErrorCode::InputFailed:
      return IssueCode::InputFailed;
  }
  return IssueCode::Unknown;
}

IssueCode MapCode(ravel::OntologyErrorCode c) {
  switch (c) {
    case ravel::OntologyErrorCode::NameAlreadyExists:
      return IssueCode::NameAlreadyExists;
    case ravel::OntologyErrorCode::InvalidColor:
      return IssueCode::InvalidColor;
    case ravel::OntologyErrorCode::InvalidShape:
      return IssueCode::InvalidShape;
    case ravel::OntologyErrorCode::InvalidArrow:
      return IssueCode::InvalidArrow;
    case ravel::OntologyErrorCode::VisuallyIdenticalNode:
      return IssueCode::VisuallyIdenticalNode;
    case ravel::OntologyErrorCode::VisuallyIdenticalRelation:
      return IssueCode::VisuallyIdenticalRelation;
  }
  return IssueCode::Unknown;
}

IssueCode MapCode(ravel::InsertErrorCode c) {
  switch (c) {
    case ravel::InsertErrorCode::IdOutOfRange:
      return IssueCode::IdOutOfRange;
    case ravel::InsertErrorCode::IdAlreadyInUse:
      return IssueCode::IdAlreadyInUse;
    case ravel::InsertErrorCode::UnknownType:
      return IssueCode::UnknownType;
    case ravel::InsertErrorCode::InvalidSize:
      return IssueCode::InvalidSize;
    case ravel::InsertErrorCode::InvalidPosition:
      return IssueCode::InvalidPosition;
    case ravel::InsertErrorCode::UnknownEndpoint:
      return IssueCode::UnknownEndpoint;
    case ravel::InsertErrorCode::DuplicateRelation:
      return IssueCode::DuplicateRelation;
  }
  return IssueCode::Unknown;
}

IssueCode MapCode(ravel::AllowedCycleErrorCode c) {
  switch (c) {
    case ravel::AllowedCycleErrorCode::InvalidCycle:
      return IssueCode::InvalidCycle;
    case ravel::AllowedCycleErrorCode::DuplicateCycle:
      return IssueCode::DuplicateCycle;
  }
  return IssueCode::Unknown;
}

template <typename ArgList>
std::vector<IssueArg> ToIssueArgs(const ArgList& in) {
  std::vector<IssueArg> out;
  out.reserve(in.size());
  for (const auto& arg : in) {
    out.push_back(std::visit([](const auto& v) -> IssueArg { return IssueArg(v); }, arg));
  }
  return out;
}

}  // namespace

std::vector<ControllerIssue> MapStorageIssues(
    const std::vector<ravel::storage::StorageError>& errs) {
  std::vector<ControllerIssue> out;
  out.reserve(errs.size());
  for (const auto& e : errs) {
    out.push_back({MapCode(e.code), ToIssueArgs(e.args)});
  }
  return out;
}

std::vector<ControllerIssue> MapSnapshotIssues(const ravel::GraphFromSnapshotError& errs) {
  std::vector<ControllerIssue> out;
  out.reserve(errs.ontology.size() + errs.insert.size());
  for (const auto& e : errs.ontology) {
    out.push_back({MapCode(e.code), ToIssueArgs(e.args)});
  }
  for (const auto& e : errs.insert) {
    out.push_back({MapCode(e.code), ToIssueArgs(e.args)});
  }
  return out;
}

std::vector<ControllerIssue> MapCycleIssues(const std::vector<ravel::AllowedCycleError>& errs) {
  std::vector<ControllerIssue> out;
  out.reserve(errs.size());
  for (const auto& e : errs) {
    out.push_back({MapCode(e.code), std::vector<IssueArg>{IssueArg(e.cycle)}});
  }
  return out;
}

ControllerErrorInfo MapLoadStoreError(const StoreErrorInfo& se) {
  ControllerErrorCode kind = ControllerErrorCode::IoError;
  switch (se.kind) {
    case StoreError::NotFound:
      kind = ControllerErrorCode::NoPath;
      break;
    case StoreError::PermissionDenied:
      kind = ControllerErrorCode::PermissionDenied;
      break;
    case StoreError::LoadFailed:
      kind = se.errors.empty() ? ControllerErrorCode::IoError : ControllerErrorCode::InvalidData;
      break;
    case StoreError::SaveFailed:
      kind = ControllerErrorCode::IoError;
      break;
  }
  return ControllerErrorInfo{kind, MapStorageIssues(se.errors)};
}

ControllerErrorInfo MapSaveStoreError(const StoreErrorInfo& se) {
  ControllerErrorCode kind = ControllerErrorCode::IoError;
  switch (se.kind) {
    case StoreError::PermissionDenied:
      kind = ControllerErrorCode::PermissionDenied;
      break;
    case StoreError::NotFound:
    case StoreError::LoadFailed:
    case StoreError::SaveFailed:
      kind = ControllerErrorCode::IoError;
      break;
  }
  return ControllerErrorInfo{kind, MapStorageIssues(se.errors)};
}

}  // namespace ravel::app
