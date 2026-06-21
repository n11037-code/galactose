cmake_minimum_required(VERSION 3.16)
project(galactose-wrapper VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network Sql)

add_executable(galactose-wrapper
    main.cpp
    ui/mainwindow.cpp
    ui/sidebar.cpp
    ui/chatview.cpp
    ui/inputbar.cpp
    ui/settingsdialog.cpp
    ui/infopanel.cpp
    ui/usagegraph.cpp
    network/ollamaclient.cpp
    data/store.cpp
    galactose.qrc
)

target_include_directories(galactose-wrapper PRIVATE
    ui
    network
    data
)

target_link_libraries(galactose-wrapper PRIVATE
    Qt6::Widgets
    Qt6::Network
    Qt6::Sql
)

if(WIN32)
    enable_language(RC)
    target_sources(galactose-wrapper PRIVATE galactose.rc)
    target_link_libraries(galactose-wrapper PRIVATE pdh dxgi)
    set_target_properties(galactose-wrapper PROPERTIES WIN32_EXECUTABLE TRUE)
elseif(UNIX AND NOT APPLE)
    target_link_libraries(galactose-wrapper PRIVATE dl)
elseif(APPLE)
    set_target_properties(galactose-wrapper PROPERTIES MACOSX_BUNDLE TRUE)
endif()

if(MSVC)
    target_compile_options(galactose-wrapper PRIVATE /utf-8)
endif()
