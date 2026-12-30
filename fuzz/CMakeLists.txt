# ============================================================================
# Fuzz target: libFuzzer-обёртка над JsonStorage::Load + Graph::FromSnapshot.
#
# Требует Clang: флаг -fsanitize=fuzzer отсутствует в MSVC. Санитайзеры
# address/undefined задаются сверху (как в job sanitizers: через
# -DCMAKE_CXX_FLAGS) — здесь добавляется только движок фуззинга.
# ============================================================================

if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR
        "[ravel] RAVEL_BUILD_FUZZ требует Clang (clang++) — "
        "-fsanitize=fuzzer в MSVC отсутствует")
endif()

add_executable(ravel_storage_fuzz storage_fuzz.cpp)
target_link_libraries(ravel_storage_fuzz PRIVATE
    ravel::storage
    ravel::core)
target_compile_options(ravel_storage_fuzz PRIVATE -fsanitize=fuzzer)
target_link_options(ravel_storage_fuzz PRIVATE -fsanitize=fuzzer)

# Структурный таргет жизненного цикла графа: случайные доменные операции
# (Add/Change/Move/Delete/Restore) с проверкой внутренних CheckInvariants.
add_executable(ravel_graph_ops_fuzz graph_ops_fuzz.cpp)
target_link_libraries(ravel_graph_ops_fuzz PRIVATE ravel::core)
target_compile_options(ravel_graph_ops_fuzz PRIVATE -fsanitize=fuzzer)
target_link_options(ravel_graph_ops_fuzz PRIVATE -fsanitize=fuzzer)

# Coverage-guided фаззинг работает только при инструментации самих библиотек,
# а не одной обёртки: fuzzer-no-link включает -fsanitize-coverage без линковки
# рантайма libFuzzer (она линкуется один раз в исполняемый файл флагом выше).
# -UNDEBUG: fuzz-job собирается в RelWithDebInfo, а иначе NDEBUG отключает
# CheckInvariants()/assert в Graph. Флаг задаём всем потребителям graph.hpp
# одинаково, чтобы inline-определение CheckInvariants не расходилось между TU.
target_compile_options(ravel_core PRIVATE -fsanitize=fuzzer-no-link -UNDEBUG)
target_compile_options(ravel_storage PRIVATE -fsanitize=fuzzer-no-link -UNDEBUG)
target_compile_options(ravel_storage_fuzz PRIVATE -UNDEBUG)
target_compile_options(ravel_graph_ops_fuzz PRIVATE -UNDEBUG)
