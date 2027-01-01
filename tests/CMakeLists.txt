# ============================================================================
# Тесты ядра (GoogleTest). Тестируем только ядро и слой приложения —
# они не требуют Qt и запускаются headless (docs/architecture.md §1.1).
# ============================================================================

file(GLOB RAVEL_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/**/*.cpp")
# Qt Test имеет собственный main и не должен попадать в headless GoogleTest.
list(REMOVE_ITEM RAVEL_TEST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/ui_test.cpp")

if(NOT RAVEL_TEST_SOURCES)
    message(STATUS "[ravel] tests: тестов пока нет — GoogleTest не подтягиваю")
    return()
endif()

# GoogleTest: ищем установленный, иначе — FetchContent (нужен интернет).
find_package(GTest 1.12 QUIET)

if(NOT GTest_FOUND)
    if(RAVEL_USE_FETCHCONTENT)
        message(STATUS "[ravel] GTest не найден локально — FetchContent (нужен интернет)")
        include(FetchContent)
        # /MD-рантайм для MSVC, иначе конфликт с Qt и нашими целями
        set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
        set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
        # Полный commit SHA тега v1.14.0 (тег теоретически перезаписываем).
        # GIT_SHALLOW не используем: shallow clone не умеет checkout по SHA.
        FetchContent_Declare(googletest
            GIT_REPOSITORY https://github.com/google/googletest.git
            GIT_TAG        f8d7d77c06936315286eb55f8de22cd23c188571)
        FetchContent_MakeAvailable(googletest)
    else()
        message(FATAL_ERROR
            "GoogleTest не найден. Включите RAVEL_USE_FETCHCONTENT=ON "
            "или установите GTest (vcpkg install gtest).")
    endif()
endif()

add_executable(ravel_tests ${RAVEL_TEST_SOURCES})

# Корень репозитория для тестов на «золотые» файлы (examples/) —
# cwd при запуске не гарантирован.
target_compile_definitions(ravel_tests PRIVATE RAVEL_REPO_ROOT="${CMAKE_SOURCE_DIR}")

target_link_libraries(ravel_tests PRIVATE
    ravel::app
    ravel::core
    ravel::storage
    GTest::gtest_main)

# Регистрация тестов в CTest: каждый TEST() — отдельный кейс.
include(GoogleTest)
gtest_discover_tests(ravel_tests
    DISCOVERY_TIMEOUT 60
    PROPERTIES LABELS "core")

if(TARGET ravel-demo)
    add_test(NAME cli_demo
        COMMAND $<TARGET_FILE:ravel-demo> "${CMAKE_SOURCE_DIR}/examples/example.ravel.json")
    set_tests_properties(cli_demo PROPERTIES
        LABELS "cli"
        PASS_REGULAR_EXPRESSION "VERIFY PASSED")
endif()

# Базовые UI-тесты — только когда приложение и Qt Test действительно доступны.
if(RAVEL_BUILD_UI AND TARGET ravel)
    find_package(Qt6 COMPONENTS Widgets Test QUIET)
    if(Qt6Widgets_FOUND AND Qt6Test_FOUND)
        add_executable(ravel_ui_tests
            ui_test.cpp
            "${CMAKE_SOURCE_DIR}/ui/src/add_node_dialog.cpp"
            "${CMAKE_SOURCE_DIR}/ui/src/add_node_type_dialog.cpp"
            "${CMAKE_SOURCE_DIR}/ui/src/add_relation_dialog.cpp"
            "${CMAKE_SOURCE_DIR}/ui/src/canvas_view.cpp"
            "${CMAKE_SOURCE_DIR}/ui/src/error_text.cpp"
            "${CMAKE_SOURCE_DIR}/ui/src/firefly.cpp"
            "${CMAKE_SOURCE_DIR}/ui/src/node_item.cpp"
            "${CMAKE_SOURCE_DIR}/ui/src/open_node_dialog.cpp"
            "${CMAKE_SOURCE_DIR}/ui/src/open_relation_dialog.cpp"
            "${CMAKE_SOURCE_DIR}/ui/src/relation_item.cpp"
            "${CMAKE_SOURCE_DIR}/ui/include/add_node_dialog.hpp"
            "${CMAKE_SOURCE_DIR}/ui/include/add_node_type_dialog.hpp"
            "${CMAKE_SOURCE_DIR}/ui/include/add_relation_dialog.hpp"
            "${CMAKE_SOURCE_DIR}/ui/include/canvas_view.hpp"
            "${CMAKE_SOURCE_DIR}/ui/include/error_text.hpp"
            "${CMAKE_SOURCE_DIR}/ui/include/firefly.hpp"
            "${CMAKE_SOURCE_DIR}/ui/include/node_item.hpp"
            "${CMAKE_SOURCE_DIR}/ui/include/open_node_dialog.hpp"
            "${CMAKE_SOURCE_DIR}/ui/include/open_relation_dialog.hpp"
            "${CMAKE_SOURCE_DIR}/ui/include/relation_item.hpp")
        set_target_properties(ravel_ui_tests PROPERTIES AUTOMOC ON)
        target_include_directories(ravel_ui_tests PRIVATE "${CMAKE_SOURCE_DIR}/ui/include")
        target_link_libraries(ravel_ui_tests PRIVATE Qt6::Test Qt6::Widgets ravel::app)

        add_test(NAME ui COMMAND ravel_ui_tests)
        set_tests_properties(ui PROPERTIES
            LABELS "ui"
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=${Qt6_DIR}/../../../plugins/platforms")

        # В отличие от ravel, тестовая цель должна сама разворачивать Qt-DLL:
        # иначе чистая Windows-сборка не запустится без предварительной сборки UI.
        if(WIN32)
            find_program(RAVEL_UI_TEST_WINDEPLOYQT
                NAMES windeployqt
                HINTS "${Qt6_DIR}/../../../bin" "$ENV{QTDIR}/bin")
            if(RAVEL_UI_TEST_WINDEPLOYQT)
                add_custom_command(TARGET ravel_ui_tests POST_BUILD
                    COMMAND "${RAVEL_UI_TEST_WINDEPLOYQT}"
                            --no-translations --compiler-runtime
                            "$<TARGET_FILE:ravel_ui_tests>"
                    COMMENT "windeployqt: копирую Qt-DLL для ravel_ui_tests")
            endif()
        endif()
    else()
        message(WARNING "[ravel] Qt 6 Test не найден — цель 'ravel_ui_tests' пропущена")
    endif()
endif()
