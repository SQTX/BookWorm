cmake_minimum_required(VERSION 3.21)
project(BookWormDbTests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Qml Sql Test)

set(SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../src)

add_executable(tst_bookcontroller
    tst_bookcontroller.cpp
    ${SRC}/controllers/bookcontroller.h
    ${SRC}/controllers/bookcontroller.cpp
    ${SRC}/database/databasemanager.h
    ${SRC}/database/databasemanager.cpp
    ${SRC}/models/book.h
    ${SRC}/models/book.cpp
    ${SRC}/models/bookmodel.h
    ${SRC}/models/bookmodel.cpp
)
target_include_directories(tst_bookcontroller PRIVATE ${SRC})
target_compile_definitions(tst_bookcontroller PRIVATE
    DESKTOP_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../..")
target_link_libraries(tst_bookcontroller PRIVATE
    Qt6::Core Qt6::Qml Qt6::Sql Qt6::Test)

# No server: temporary files only.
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

# Run by hand, not by run-db-tests.sh: records what the PostgreSQL version
# answers into expected-1.9.json. See record_snapshot.cpp.
add_executable(record_snapshot EXCLUDE_FROM_ALL
    record_snapshot.cpp
    snapshot.h
    ${SRC}/achievements/achievementcatalog.h
    ${SRC}/achievements/achievementcatalog.cpp
    ${SRC}/achievements/achievementmanager.h
    ${SRC}/achievements/achievementmanager.cpp
    ${SRC}/database/databasemanager.h
    ${SRC}/database/databasemanager.cpp
    ${SRC}/loans/loanmanager.h
    ${SRC}/loans/loanmanager.cpp
    ${SRC}/models/book.h
    ${SRC}/models/book.cpp
    ${SRC}/sync/syncrepository.h
    ${SRC}/sync/syncrepository.cpp
)
target_include_directories(record_snapshot PRIVATE ${SRC} ${SRC}/achievements ${SRC}/loans)
target_link_libraries(record_snapshot PRIVATE Qt6::Core Qt6::Qml Qt6::Sql)
