cmake_minimum_required(VERSION 3.24)
project(rudi-fm-gui LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(WITH_KF6 "Use KStatusNotifierItem instead of QSystemTrayIcon" OFF)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Network)
find_package(Corrosion REQUIRED)
find_package(CxxQt 0.10 QUIET)
if(NOT CxxQt_FOUND)
    include(FetchContent)
    FetchContent_Declare(
        CxxQt
        GIT_REPOSITORY https://github.com/KDAB/cxx-qt-cmake.git
        GIT_TAG 0.10.0
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(CxxQt)
endif()

if(WITH_KF6)
    find_package(KF6StatusNotifierItem REQUIRED)
    find_package(KF6Notifications REQUIRED)
endif()

cxx_qt_import_crate(
    MANIFEST_PATH ${CMAKE_CURRENT_SOURCE_DIR}/../crates/rudi-qt/Cargo.toml
    CRATES rudi_qt
    LOCKED
    QT_MODULES Qt6::Core Qt6::Gui Qt6::Widgets
)

add_executable(rudi-fm-gui
    src/main.cpp
    src/MainWindow.cpp
    src/ChannelDelegate.cpp
    src/ChannelFilterModel.cpp
    src/ShowFilterModel.cpp
    src/CoverCache.cpp
    src/ElidedLabel.cpp
    src/VisualizerWidget.cpp
)
target_link_libraries(rudi-fm-gui PRIVATE rudi_qt Qt6::Widgets Qt6::Network)
if(WITH_KF6)
    target_compile_definitions(rudi-fm-gui PRIVATE WITH_KF6)
    target_link_libraries(rudi-fm-gui PRIVATE KF6::StatusNotifierItem KF6::Notifications)
endif()
