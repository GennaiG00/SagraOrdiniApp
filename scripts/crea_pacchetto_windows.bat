@echo off
rem Crea la cartella "dist\SagraOrdini" con il programma e tutte le librerie Qt.
rem Da lanciare su un PC Windows con Qt installato (es. C:\Qt\6.11.2\msvc2022_64)
rem dal "Prompt dei comandi" nella cartella del progetto:   scripts\crea_pacchetto_windows.bat
setlocal
if "%QT_DIR%"=="" set QT_DIR=C:\Qt\6.11.2\msvc2022_64

cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="%QT_DIR%" || exit /b 1
cmake --build build-release --target SagraOrdini --config Release || exit /b 1

if exist dist\SagraOrdini rmdir /s /q dist\SagraOrdini
mkdir dist\SagraOrdini
copy build-release\Release\SagraOrdini.exe dist\SagraOrdini\ >nul 2>&1 || copy build-release\SagraOrdini.exe dist\SagraOrdini\ >nul
"%QT_DIR%\bin\windeployqt.exe" --release --no-translations dist\SagraOrdini\SagraOrdini.exe || exit /b 1

echo.
echo Fatto: dist\SagraOrdini  (copiala sul PC della sagra, oppure crea un installer con Inno Setup: scripts\installer_windows.iss)
