cmake_minimum_required(VERSION 3.16)

project(SagraOrdini VERSION 0.9.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network PrintSupport)
# Telecamera per leggere i QR dei clienti: facoltativa (senza Qt Multimedia resta il lettore USB)
find_package(Qt6 OPTIONAL_COMPONENTS Multimedia)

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
        aes256.h
        crypto.h
        crypto.cpp
        account.h
        account.cpp
        kitchenlink.h
        kitchenlink.cpp
        cleanup.h
        cleanup.cpp
        qrorder.h
        qrorder.cpp
        third_party/qrcodegen/qrcodegen.hpp
        third_party/qrcodegen/qrcodegen.cpp
)

# Parti facoltative: si attivano da sole se i file sono presenti nel progetto
set(SAGRA_HAS_SIM OFF)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cashwindow_sim.cpp")
    set(SAGRA_HAS_SIM ON)
    list(APPEND SOURCES cashwindow_sim.cpp)
endif()
set(SAGRA_HAS_QRDECODER OFF)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/qrdecoder.cpp" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/quirc/quirc.c")
    set(SAGRA_HAS_QRDECODER ON)
    list(APPEND SOURCES
        qrdecoder.h
        qrdecoder.cpp
        third_party/quirc/quirc.h
        third_party/quirc/quirc_internal.h
        third_party/quirc/quirc.c
        third_party/quirc/decode.c
        third_party/quirc/identify.c
        third_party/quirc/version_db.c
    )
endif()

# ---------------------------------------------------------------------------
# Icona e informazioni del programma
# ---------------------------------------------------------------------------
set(APP_ICON_MAC "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.icns")
set_source_files_properties(${APP_ICON_MAC} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
set(APP_ICON_WIN "")
if(WIN32)
    set(APP_ICON_WIN "${CMAKE_CURRENT_BINARY_DIR}/app_icon.rc")
    file(WRITE ${APP_ICON_WIN} "IDI_ICON1 ICON \"${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.ico\"\n")
endif()

qt_add_executable(SagraOrdini MACOSX_BUNDLE WIN32 ${SOURCES} ${APP_ICON_MAC} ${APP_ICON_WIN})
target_link_libraries(SagraOrdini PRIVATE Qt6::Widgets Qt6::Network Qt6::PrintSupport)
if(WIN32)
    target_link_libraries(SagraOrdini PRIVATE crypt32)   # DPAPI: codice cucina ricordato sul PC
endif()
if(SAGRA_HAS_SIM)
    target_compile_definitions(SagraOrdini PRIVATE SAGRA_SIM)
endif()
if(TARGET Qt6::Multimedia AND SAGRA_HAS_QRDECODER)
    target_link_libraries(SagraOrdini PRIVATE Qt6::Multimedia)
    target_compile_definitions(SagraOrdini PRIVATE SAGRA_CAMERA)
    message(STATUS "Telecamera per i QR: attiva (Qt Multimedia trovato)")
else()
    message(STATUS "Telecamera per i QR: NON attiva (manca Qt Multimedia o qrdecoder/quirc): resta il lettore USB")
endif()
qt_add_resources(SagraOrdini "risorse" PREFIX "/" FILES resources/icon.png)

set_target_properties(SagraOrdini PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/resources/Info.plist.in"
    MACOSX_BUNDLE_BUNDLE_NAME "Sagra Ordini"
    MACOSX_BUNDLE_GUI_IDENTIFIER "it.sagraordini.app"
    MACOSX_BUNDLE_ICON_FILE "icon.icns"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
)

# ---------------------------------------------------------------------------
# Installazione / pacchetto: copia accanto al programma le librerie Qt necessarie
# (vedi scripts/crea_pacchetto_mac.sh e scripts/crea_pacchetto_windows.bat)
# ---------------------------------------------------------------------------
install(TARGETS SagraOrdini
    BUNDLE DESTINATION .
    RUNTIME DESTINATION .
)
qt_generate_deploy_app_script(
    TARGET SagraOrdini
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
