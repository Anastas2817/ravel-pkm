# Итоговый технический отчёт

Проект: **Ravel** — десктопное приложение для ручного проектирования персональных баз знаний в форме ориентированного графа с типизированными связями (C++23, Qt 6 Widgets). Репозиторий: <https://github.com/Anastas2817/ravel-pkm>.

Документ — краткая сводка на 2026-12-11. Полные версии: [spec.md](spec.md) (спецификация), [architecture.md](architecture.md) + [C4-диаграммы](assets/c4/) (устройство и причины решений), [implementation.md](implementation.md) (правила и разборы), [roadmap.md](roadmap.md) (критерии и статус).

## 1. Постановка задачи и критерий успеха

**Задача.** Существующие PKM-инструменты либо не имеют графовой структуры, либо не дают явной типизированной структуры. Цель — MVP десктопного редактора, в котором пользователь вручную проектирует граф знаний: узлы с типами, типизированные связи, канвас, сохранение в читаемый JSON, undo/redo, автоматическая раскладка.

**Критерий успеха** (SMART-цель из [roadmap.md](roadmap.md), неделя 12): пользователь создаёт граф из ≥ 20 узлов и ≥ 30 связей на канвасе; сохранение/загрузка в git-friendly JSON без потерь (round-trip подтверждён автотестом); автоматическая раскладка с меньшим числом пересечений, чем наивная слоистая; undo/redo любого действия; покрытие ядра ≥ 70 % строк (gcovr-гейт в CI); CI зелёный.

**Статус на 2026-12-11.** Этапы 1 (ядро) и 2 (канвас) закрыты, undo/redo подключён досрочно; этап 3 (раскладка) в работе — закрыто обнаружение циклов (R20) и хабов (тень-совет). Критерии по покрытию и CI выполнены, критерий раскладки — в процессе.

## 2. Устройство программы: кто за что отвечает

Четыре слоя, односторонние зависимости `UI → App → Core`, `App → Storage` (диаграммы [C1–C4](assets/c4/C1.png) — источник истины по составу):

| Слой | Каталог | Ответственность |
|---|---|---|
| Core | `core/` (`graph.hpp`, `algorithms.hpp`) | Модель `Graph` и её инварианты; DTO `Node/Relation/Position`; анализ структуры (`FindCycleHints`, `FindHubHints`) — только чтение |
| App | `app/` (`controller.hpp`, `command.hpp`) | Единственный посредник UI↔Core: команды (Add/Delete/Move/Change), летопись `CommandChronicle` с undo/redo, DTO `NodeView/RelationView` для чтения |
| Storage | `storage/` (`storage.hpp`) | Сериализация `FileDoc` (snapshot + allowed_cycles) в JSON; только синтаксис, семантику проверяет `Graph::FromSnapshot` |
| UI | `ui/` (Qt 6) | `MainWindow` + `CanvasView`, сцена `NodeItem/RelationItem`, диалоги, светлячок `Firefly`; не содержит состояния модели |

Ключевые решения и их альтернативы зафиксированы в [architecture.md](architecture.md) и [ADR-001…004](adr/): команды вместо прямых мутаций (инвариант 7), пассивная view с reconcile вместо Observer (отклонён, R12), позиции вне идентичности узла (ADR-003), индекс доступа по инцидентности (ADR-004).

## 3. Данные и ошибки между частями

- **UI → App:** вызовы фасада `Controller` (мутации — только команды; чтение — DTO `NodeView`/`RelationView`, подсказки `HubHints`). Архитектурная проверка в CI: `ui/` не включает `graph.hpp` напрямую.
- **App → Core:** мутации через объекты команд (`AnyCommand` — variant), анализ через `const Graph&`.
- **Ошибки:** без исключений через границы слоёв — `ControllerResult = std::expected<void, ControllerError>` (`NoPath`, `IoError`, `NothingToUndo`, `NothingToRedo`); команды возвращают `CommandResult`. UI переводит коды в человекочитаемые сообщения (`mainwindow.cpp`). Исключения допустимы только внутри `JsonStorage::Load`/`Graph::FromSnapshot` на битом входе и ловятся в `Controller::Open` → `IoError`.
- **App ↔ Storage:** `FileDoc` — единственная единица обмена; версия формата проверяется при загрузке.

## 4. Где хранится состояние и кто его меняет

Всё состояние сессии — в `Controller::SessionState`: `Graph` + `CommandChronicle` (курсор bookmark для undo/redo) + `allowed_cycles` + `file_path` + `saved_bookmark` (индикатор «есть несохранённые изменения»). Меняет его только `Controller`; прямых мутаций `Graph` извне нет (инвариант 7) — это гарантирует, что undo/redo воспроизводит состояние как строгую последовательность команд. UI состояния модели не хранит: `ResyncScene` идемпотентно приводит сцену к read-модели по id (Change-in-place для живых айтемов).

## 5. Сквозной сценарий: «добавить узел и сохранить файл»

1. Двойной клик по канвасу: `CanvasView` → жест в `MainWindow` (`ui/canvas_view.cpp`, `ui/mainwindow.cpp`).
2. `MainWindow` открывает `AddNodeDialog`, получает принятые значения, вызывает `Controller::AddNode(...)`.
3. `Controller` создаёт `AddNodeCmd`, кладёт в `CommandChronicle::Execute` → `Do()` мутирует `Graph` (проверка инвариантов, выдача `NodeId`).
4. `MainWindow::ResyncScene` читает `Controller::Nodes()` (DTO), сопоставляет по id, создаёт новый `NodeItem`; подсказки `RefreshHubHints()` обновляют тени хабов.
5. `Ctrl+S` → `Controller::Save()` → `Graph::ToSnapshot()` → `FileDoc{snapshot, allowed_cycles}` → `JsonStorage::Save` (атомарно). Ошибка записи вернулась бы `ControllerError::IoError` и показалась диалогом.
6. `Ctrl+Z` → `Chronicle` двигает bookmark назад, `Undo()` команды возвращает `Graph` ровно в прежнее состояние; сцена пересобирается тем же `ResyncScene`.

## 6. Воспроизводимость

Шаги (подробно — [README.md](../README.md), «Сборка»):

```
git clone https://github.com/Anastas2817/ravel-pkm.git
cmake -B build -DCMAKE_BUILD_TYPE=Release   # зависимости (GoogleTest, nlohmann/json) — FetchContent
cmake --build build --parallel
ctest --test-dir build --output-on-failure  # ядро без Qt: -DRAVEL_BUILD_UI=OFF
```

Запуск UI: `build/bin/Release/ravel.exe` (Windows; `windeployqt` выполняется автоматически), пример базы — `examples/`.

**CI (GitHub Actions, `.github/workflows/ci.yml`)** — зелёный на финальном push:

- `core`: матрица из **5 конфигураций** — Windows MSVC 2022 Debug/Release, Windows clang-cl Debug, Ubuntu GCC Debug/Release (на GCC `-Wall -Wextra -Werror`); сборка + прогон тестов;
- `ui`: компиляция UI-цели на Ubuntu + Qt 6 (ловит дрейф сигнатур фасада);
- `sanitizers`: ASan+UBSan (ручное индексирование `id − 1` по плотным векторам — зона риска off-by-one);
- `coverage`: gcovr с гейтом `--fail-under-line=85` по строкам `core/storage/app`;
- `tidy`: clang-tidy 19.1.0.1, `--warnings-as-errors=*`;
- `format`: clang-format 19.1.5 `--dry-run --Werror`;
- `architecture`: скрипт-инвариант «UI не включает `graph.hpp` напрямую»;
- `fuzz`: libFuzzer + ASan/UBSan, 120 с, посев из `examples/*.ravel.json`, цели — `JsonStorage::Load` и `Graph::FromSnapshot`.

## 7. Проверка корректности

- **110 автотестов** (GoogleTest, 7 файлов в `tests/`): инварианты `Graph` (34), команды и undo/redo контроллера (35+7), сериализация и некорректные файлы (16), алгоритмы циклов/хабов с границами порога (15).
- **Property-based фаззер**: 25 сидов × 150 случайных операций с оракулами полного undo, redo и round-trip (`tests/property_test.cpp`).
- **Golden-тест**: `ExampleFile.ResaveIsByteIdentical` — повторное сохранение примерной базы побайтово детерминировано (git-friendly формат).
- **Граница и отказ**: битый JSON, дубли id, отсутствующий `format_version`, `next_id` ≤ max id — отдельные тесты (`tests/storage_test.cpp`, неделя 3 roadmap); отказ чтения доходит до UI как `IoError`, без краша (проверяется и fuzz-job'ом).

## 8. Одно новое требование → какие части кода менять

Пример: «у узла появляется список тегов». Затронуты: `core` — DTO `Node` (новое поле) и `GraphSnapshot`; `storage` — схема JSON и версия формата (`FileDoc`); `app` — `NodeView`, `AddNodeCmd/ChangeNodeCmd` (сигнатуры и Undo); `ui` — `AddNodeDialog`, отрисовка в `NodeItem`. **Не затронуты:** `CommandChronicle`, `ResyncScene`, алгоритмы — границы слоёв локализуют изменение. Если бы требование было аналитическим («найти теги-циклы»), менялся бы только `core/algorithms` + одна строка фасада в `Controller` — UI получил бы результат через существующий DTO-канал.

## 9. Известные ограничения

**Технические:**

- У UI нет автотестов — job `ui` проверяет только факт компиляции; ручная проверка за автором (сознательный компромисс: Qt-тестирование сцен дороже пользы на этом масштабе).
- `FullViewportUpdate` в `MainWindow` — полный перерендер вьюпорта вместо минимального: региональные обновления оставляли смазывание за перетаскиваемыми связями (корень — в отложенной обработке dirty-айтемов Qt); на 10²–10³ айтемах незаметно, точка пересмотра — эпоха Layout ([mainwindow.cpp:45](../ui/src/mainwindow.cpp)).
- На MSVC нет warnings-as-errors (системные заголовки nlohmann/json шумят на /W4); дисциплина -Werror держится на GCC-джобах.
- Порог покрытия 85 % ратифицирует измеренное, а не желаемое: поднимается после прогонов, не опускается.
- `ResyncScene` — полный проход по сцене; на 10³ сущностей пренебрежимо, точка пересмотра — эпоха Layout.
- Нет UI-словаря типов

**Продуктовые:**

- Local-first: база — один JSON-файл, без облака, синхронизации и совместного редактирования (осознанная граница, [spec.md](spec.md)).
- Автораскладка (модифицированный Сугияма) в работе — этап 3; сейчас из анализа доступны циклы (R20, пометка жестом светлячка R21) и хабы.
- Сервер обмена проекциями («Библиотека идей») — только перспектива ([perspectives.md](perspectives.md) §11), в MVP не входит.

## 10. Выводы

Критерии этапов 1–2 и инфраструктурные цели выполнены и подтверждены автоматически: ядро с гарантиями инвариантов и полным undo/redo, детерминированный git-friendly формат, 110+ тестов с property-оракулами, покрытие с CI-гейтом 85 %, сборка на трёх компиляторах (MSVC, clang-cl, GCC) в пяти конфигурациях плюс sanitizers/fuzz/tidy. Архитектурная ставка — команды + пассивная view — подтвердилась тем, что undo/redo, открытие файла и внешние изменения идут одним путём reconcile. Главный открытый фронт — раскладка (этап 3).
