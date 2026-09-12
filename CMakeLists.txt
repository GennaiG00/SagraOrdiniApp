cmake_minimum_required(VERSION 3.16)

project(SagraOrdini VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network PrintSupport)

qt_standard_project_setup()

# Lista dei file sorgente condivisi
# Lista dei file sorgente condivisi
set(SOURCES
        main.cpp
        product.h
        logindialog.h
        logindialog.cpp
        cashwindow.h
        cashwindow.cpp
        kitchenwindow.h
        kitchenwindow.cpp
        archivedialog.h     # NUOVO
        archivedialog.cpp   # NUOVO
)

# Target 1: SagraOrdini
qt_add_executable(SagraOrdini ${SOURCES}
        archivedialog.cpp
        archivedialog.h)
target_link_libraries(SagraOrdini PRIVATE Qt6::Widgets Qt6::Network Qt6::PrintSupport)

# Target 2: appSagraApp
qt_add_executable(appSagraApp ${SOURCES})
target_link_libraries(appSagraApp PRIVATE Qt6::Widgets Qt6::Network Qt6::PrintSupport)