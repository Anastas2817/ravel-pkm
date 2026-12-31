// Fuzz target: JsonStorage::Load + Graph::FromSnapshot + advisors + AllowedCycles.
//
// Валидация снапшота ручная и длинная — именно тот код, который ломают
// malformed-входы. Property-тесты покрывают штатные пути; здесь — мутации.
// Отказ валидации через std::expected или исключение — легальный исход (вход отбраковывается),
// крашем считается то, что ловят ASan/UBSan, либо возврат 1 из логического оракула AllowedCycles
// (неканонический/несортированный/дублирующийся список принятых пометок).

#include "algorithms.hpp"
#include "allowed_cycles.hpp"
#include "graph.hpp"
#include "storage.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <sstream>
#include <string>

namespace {

// Oracle: non-empty canonical cycles (max relation id first), outer list sorted,
// no duplicates. Only called on output of AllowedCycles, never on raw fuzzer input.
bool IsWellFormed(const ravel::AllowedCycles::CycleList& marks) {
  if (!std::ranges::is_sorted(marks) || std::ranges::adjacent_find(marks) != marks.end()) {
    return false;
  }
  for (const auto& cycle : marks) {
    if (cycle.empty() || cycle.front() != *std::ranges::max_element(cycle)) {
      return false;
    }
  }
  return true;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const std::string input(reinterpret_cast<const char*>(data), size);
  std::istringstream in(input);
  try {
    const auto loaded = ravel::storage::JsonStorage::Load(in);
    if (!loaded) {
      return 0;  // Malformed JSON/schema is rejected via LoadResult.
    }
    const ravel::storage::FileDoc& doc = *loaded;
    const auto graph_result = ravel::Graph::FromSnapshot(doc.snapshot);
    if (!graph_result) {
      return 0;  // Ontology/graph invariant violation is rejected via FromSnapshotResult.
    }
    const ravel::Graph& graph = *graph_result;
    (void)ravel::FindCycleHints(graph);
    (void)ravel::FindHubHints(graph);

    auto marks = ravel::AllowedCycles::FromCycles(graph, doc.allowed_cycles);
    if (marks.has_value()) {
      if (!IsWellFormed(marks->Cycles(graph))) {
        return 1;  // FromCycles accepted marks violating its canonical/unique contract
      }
      // FilterHints on accepted marks must not throw DomainError and must preserve
      // canonicality, sortedness and uniqueness of surviving marks.
      try {
        (void)marks->FilterHints(graph);
      } catch (const ravel::DomainError&) {
        return 1;
      }
      if (!IsWellFormed(marks->Cycles(graph))) {
        return 1;
      }
    }
  } catch (...) {
    // Malformed input or resource failure is not a memory-safety crash.
  }
  return 0;
}
