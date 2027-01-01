#ifndef RAVEL_APP_INCLUDE_ISSUE_MAPPING_HPP_
#define RAVEL_APP_INCLUDE_ISSUE_MAPPING_HPP_

#include <cstdint>
#include <expected>
#include <string>
#include <variant>
#include <vector>

namespace ravel {
struct GraphFromSnapshotError;
struct AllowedCycleError;
}  // namespace ravel

namespace ravel::storage {
struct StorageError;
}  // namespace ravel::storage

namespace ravel::app {
struct StoreErrorInfo;

/// Structured argument of an issue: UI converts it to QString without core types.
using IssueArg = std::variant<std::uint64_t, double, std::string, std::vector<std::uint64_t>>;

/// Fine-grained cause for UI formatting. Positional args layout (U=uint64, D=double, S=string,
/// L=vector<uint64>; R marks runtime entity ids to remap via session LUT before UI):
/// NonObject/UnknownKey/NonArray/MissingKey/RepeatedTypeName: S,S; WrongFieldType: S,S,S;
/// InvalidFormatVersion: U(expected),S(actual); ParseError: S; Output/UTF8/InputFailed: {};
/// NameAlreadyExists: S(name); InvalidColor: S(name),S(color); InvalidShape/Arrow:
/// S(name),S(value);
/// VisuallyIdenticalNode: S(name),S(existing),S(color),S(shape),S(frame);
/// VisuallyIdenticalRelation: S(name),S(existing),S(color),S(arrow),U(symmetric 0/1);
/// IdOutOfRange: U(R id),U(max); IdAlreadyInUse: U(R
/// id); UnknownType: U(R id),S(type); InvalidSize: U(R id),D(size); InvalidPosition: U(R
/// id),D(x),D(y); UnknownEndpoint: U(R id),U(R from),U(R to); DuplicateRelation: U(R id),U(R
/// from),U(R to),S(type); InvalidCycle/DuplicateCycle: L(relation ids); Unknown: {}.
enum class IssueCode : std::uint8_t {
  NonObject,
  UnknownKey,
  NonArray,
  WrongFieldType,
  MissingKey,
  InvalidFormatVersion,
  RepeatedTypeName,
  ParseError,
  OutputFailed,
  InvalidUTF8,
  InputFailed,
  NameAlreadyExists,
  InvalidColor,
  InvalidShape,
  InvalidArrow,
  VisuallyIdenticalNode,
  VisuallyIdenticalRelation,
  IdOutOfRange,
  IdAlreadyInUse,
  UnknownType,
  InvalidSize,
  InvalidPosition,
  UnknownEndpoint,
  DuplicateRelation,
  InvalidCycle,
  DuplicateCycle,
  Unknown
};

/// One structured problem to show; UI formats code+args via translation tables.
struct ControllerIssue {
  IssueCode code;
  std::vector<IssueArg> args;
};

enum class ControllerErrorCode : std::uint8_t { NoPath, PermissionDenied, IoError, InvalidData };

/// Controller failure: coarse category for branching + detailed issues for UI.
struct ControllerErrorInfo {
  ControllerErrorCode kind;
  std::vector<ControllerIssue> issues;
};
using ControllerResult = std::expected<void, ControllerErrorInfo>;

/// Translates port load/save failure into Controller error category + structured issues.
ControllerErrorInfo MapLoadStoreError(const StoreErrorInfo& se);
ControllerErrorInfo MapSaveStoreError(const StoreErrorInfo& se);

/// Converts Storage, snapshot (ontology + insert) and cycle errors for UI without variants.
/// Ontology issues precede entity issues in MapSnapshotIssues (root causes first).
std::vector<ControllerIssue> MapStorageIssues(
    const std::vector<ravel::storage::StorageError>& errs);
std::vector<ControllerIssue> MapSnapshotIssues(const ravel::GraphFromSnapshotError& errs);
std::vector<ControllerIssue> MapCycleIssues(const std::vector<ravel::AllowedCycleError>& errs);

}  // namespace ravel::app

#endif  // RAVEL_APP_INCLUDE_ISSUE_MAPPING_HPP_
