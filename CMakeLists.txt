cmake_minimum_required(VERSION 3.14)
project(nummus C)

include(FetchContent)
FetchContent_Declare(cui
    GIT_REPOSITORY https://github.com/yappologistic/CUI.git
    GIT_TAG v1.5.0)
FetchContent_MakeAvailable(cui)

# SQLite amalgamation, pinned by release URL and hash for reproducible builds.
FetchContent_Declare(sqlite3
    URL https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip
    URL_HASH SHA3_256=d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR sqlite-amalgamation-3550000)
FetchContent_MakeAvailable(sqlite3)

add_library(sqlite3 STATIC ${sqlite3_SOURCE_DIR}/sqlite3.c)
target_include_directories(sqlite3 PUBLIC ${sqlite3_SOURCE_DIR})
target_compile_definitions(sqlite3 PRIVATE
    SQLITE_THREADSAFE=0
    SQLITE_DQS=0
    SQLITE_DEFAULT_FOREIGN_KEYS=1)

add_executable(nummus
    main.c
    src/database/database.c
    src/core/date.c
    src/core/money.c
    src/repositories/repository.c
    src/repositories/account_repository.c
    src/repositories/category_repository.c
    src/repositories/transaction_repository.c
    src/repositories/transfer_repository.c
    src/repositories/budget_repository.c
    src/repositories/goal_repository.c
    src/services/transaction_service.c
    src/services/transfer_service.c
    src/services/budget_service.c
    src/services/settings_service.c
    src/services/goal_service.c
    src/services/account_service.c
    src/services/category_service.c
    src/ui/transactions_page.c
    src/ui/accounts_page.c
    src/ui/categories_page.c
    src/ui/budgets_page.c
    src/ui/dashboard_page.c
    src/ui/analytics_page.c
    src/ui/goals_page.c
    src/ui/settings_page.c)
target_include_directories(nummus PRIVATE src)
target_link_libraries(nummus PRIVATE cui::cui sqlite3)
if(WIN32)
    target_sources(nummus PRIVATE src/app.rc)
endif()

add_custom_command(TARGET nummus POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:nummus>/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/src/assets/logo.png"
        "$<TARGET_FILE_DIR:nummus>/assets/logo.png")
cui_app_target(nummus)

# Data and service tests: no CUI dependency.
enable_testing()
add_executable(nummus_tests
    tests/test_main.c
    src/database/database.c
    src/repositories/repository.c
    src/repositories/account_repository.c
    src/repositories/category_repository.c
    src/repositories/transaction_repository.c
    src/repositories/transfer_repository.c
    src/repositories/budget_repository.c
    src/repositories/goal_repository.c)
target_include_directories(nummus_tests PRIVATE src)
target_link_libraries(nummus_tests PRIVATE sqlite3)
add_test(NAME nummus_tests COMMAND nummus_tests)

add_executable(nummus_service_tests
    tests/test_service.c
    src/database/database.c
    src/core/date.c
    src/core/money.c
    src/repositories/repository.c
    src/repositories/account_repository.c
    src/repositories/category_repository.c
    src/repositories/transaction_repository.c
    src/repositories/transfer_repository.c
    src/repositories/budget_repository.c
    src/repositories/goal_repository.c
    src/services/transaction_service.c
    src/services/transfer_service.c
    src/services/budget_service.c
    src/services/settings_service.c
    src/services/goal_service.c
    src/services/account_service.c
    src/services/category_service.c)
target_include_directories(nummus_service_tests PRIVATE src)
target_link_libraries(nummus_service_tests PRIVATE sqlite3)
add_test(NAME nummus_service_tests COMMAND nummus_service_tests)
