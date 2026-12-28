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
