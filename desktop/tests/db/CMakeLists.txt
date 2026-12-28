cmake_minimum_required(VERSION 3.21)
project(BookWormDbTests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Network Qml Sql Test)
# The one of macOS, which Qt uses as well.
find_package(SQLite3 REQUIRED)

set(SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../src)
set(DATABASE
    ${SRC}/database/databasemanager.h
    ${SRC}/database/databasemanager.cpp
    ${SRC}/database/library.h
    ${SRC}/database/library.cpp
    ${SRC}/database/nameorder.h
    ${SRC}/database/nameorder.cpp
    ${SRC}/database/transaction.h
    ${SRC}/models/book.h
    ${SRC}/models/book.cpp
)

add_executable(tst_bookcontroller
    tst_bookcontroller.cpp
    ${SRC}/controllers/bookcontroller.h
    ${SRC}/controllers/bookcontroller.cpp
    ${DATABASE}
    ${SRC}/models/bookmodel.h
    ${SRC}/models/bookmodel.cpp
)
target_include_directories(tst_bookcontroller PRIVATE ${SRC})
target_compile_definitions(tst_bookcontroller PRIVATE
    DESKTOP_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../..")
target_link_libraries(tst_bookcontroller PRIVATE
    Qt6::Core Qt6::Qml Qt6::Sql Qt6::Test)

# Opening a file, its schema, and reading old dumps into it.
add_executable(tst_library
    tst_library.cpp
    ${SRC}/backup/dumpimporter.h
    ${SRC}/backup/dumpimporter.cpp
    ${SRC}/database/library.h
    ${SRC}/database/library.cpp
)
target_include_directories(tst_library PRIVATE ${SRC})
target_compile_definitions(tst_library PRIVATE
    DESKTOP_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../..")
target_link_libraries(tst_library PRIVATE Qt6::Core Qt6::Sql Qt6::Test)

# The queries, against what version 1.9 answered.
add_executable(tst_database
    tst_database.cpp
    snapshot.h
    ${SRC}/achievements/achievementcatalog.h
    ${SRC}/achievements/achievementcatalog.cpp
    ${SRC}/achievements/achievementmanager.h
    ${SRC}/achievements/achievementmanager.cpp
    ${SRC}/backup/dumpimporter.h
    ${SRC}/backup/dumpimporter.cpp
    ${SRC}/loans/loanmanager.h
    ${SRC}/loans/loanmanager.cpp
    ${SRC}/sync/syncrepository.h
    ${SRC}/sync/syncrepository.cpp
    ${DATABASE}
)
target_include_directories(tst_database PRIVATE ${SRC} ${SRC}/achievements ${SRC}/loans)
target_compile_definitions(tst_database PRIVATE
    DESKTOP_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../..")
target_link_libraries(tst_database PRIVATE Qt6::Core Qt6::Qml Qt6::Sql Qt6::Test)

# The archive a backup writes, and restoring one.
add_executable(tst_backup
    tst_backup.cpp
    ${SRC}/backup/followrestores.h
    ${SRC}/controllers/bookcontroller.h
    ${SRC}/controllers/bookcontroller.cpp
    ${SRC}/models/bookmodel.h
    ${SRC}/models/bookmodel.cpp
    ${SRC}/statistics/statisticsprovider.h
    ${SRC}/statistics/statisticsprovider.cpp
    snapshot.h
    ${SRC}/achievements/achievementcatalog.h
    ${SRC}/achievements/achievementcatalog.cpp
    ${SRC}/achievements/achievementmanager.h
    ${SRC}/achievements/achievementmanager.cpp
    ${SRC}/backup/backupmanager.h
    ${SRC}/backup/backupmanager.cpp
    ${SRC}/backup/dumpimporter.h
    ${SRC}/backup/dumpimporter.cpp
    ${SRC}/loans/loanmanager.h
    ${SRC}/loans/loanmanager.cpp
    ${SRC}/sync/syncrepository.h
    ${SRC}/sync/syncrepository.cpp
    ${DATABASE}
)
target_include_directories(tst_backup PRIVATE ${SRC} ${SRC}/achievements ${SRC}/loans)
target_compile_definitions(tst_backup PRIVATE
    DESKTOP_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../..")
target_link_libraries(tst_backup PRIVATE Qt6::Core Qt6::Qml Qt6::Sql Qt6::Test SQLite::SQLite3)

# When sync may reach the server, and what it leaves alone. With a Keychain of its
# own: the real one would show a permission panel.
add_executable(tst_sync
    tst_sync.cpp
    fakekeychain.h
    fakekeychain.cpp
    ${SRC}/achievements/achievementcatalog.h
    ${SRC}/achievements/achievementcatalog.cpp
    ${SRC}/achievements/achievementmanager.h
    ${SRC}/achievements/achievementmanager.cpp
    ${SRC}/backup/backupmanager.h
    ${SRC}/backup/backupmanager.cpp
    ${SRC}/backup/dumpimporter.h
    ${SRC}/backup/dumpimporter.cpp
    ${SRC}/sync/apiclient.h
    ${SRC}/sync/apiclient.cpp
    ${SRC}/sync/firststart.h
    ${SRC}/sync/syncmanager.h
    ${SRC}/sync/syncmanager.cpp
    ${SRC}/sync/syncrepository.h
    ${SRC}/sync/syncrepository.cpp
    ${DATABASE}
)
target_include_directories(tst_sync PRIVATE ${SRC} ${SRC}/achievements)
target_compile_definitions(tst_sync PRIVATE
    DESKTOP_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../..")
target_link_libraries(tst_sync PRIVATE Qt6::Core Qt6::Network Qt6::Qml Qt6::Sql Qt6::Test)
