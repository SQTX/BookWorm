cmake_minimum_required(VERSION 3.21)
project(BookWormCppTests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Test)

set(SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../src)

# Only the class under test: nothing here may reach the database or settings.
add_executable(tst_catalogclient
    tst_catalogclient.cpp
    ${SRC}/catalog/catalogclient.h
    ${SRC}/catalog/catalogclient.cpp
)
target_include_directories(tst_catalogclient PRIVATE ${SRC})
target_link_libraries(tst_catalogclient PRIVATE
    Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Test)
