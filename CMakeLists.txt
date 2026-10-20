cmake_minimum_required(VERSION 3.16)

project(SagraOrdini VERSION 0.5 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network PrintSupport)

qt_standard_project_setup()

# Sorgenti condivisi
set(SOURCES
        main.cpp
        product.h
        product.cpp
        theme.h
        theme.cpp
        uiwidgets.h
        uiwidgets.cpp
        logindialog.h
        logindialog.cpp
        cashwindow.h
        cashwindow.cpp
        kitchenwindow.h
        kitchenwindow.cpp
        archivedialog.h
        archivedialog.cpp
        menueditordialog.h
        menueditordialog.cpp
        appconfig.h
        aes256.h
        crypto.h
        crypto.cpp
        account.h
        account.cpp
)

# Target 1: SagraOrdini
qt_add_executable(SagraOrdini ${SOURCES})
target_link_libraries(SagraOrdini PRIVATE Qt6::Widgets Qt6::Network Qt6::PrintSupport)

# Target 2: appSagraApp
qt_add_executable(appSagraApp ${SOURCES})
target_link_libraries(appSagraApp PRIVATE Qt6::Widgets Qt6::Network Qt6::PrintSupport)
