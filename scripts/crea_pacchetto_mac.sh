#!/bin/bash
# Crea "Sagra Ordini.dmg" da installare su qualsiasi Mac (trascina l'app in Applicazioni).
# Uso:  apri il Terminale nella cartella del progetto e lancia   bash scripts/crea_pacchetto_mac.sh
set -euo pipefail

cd "$(dirname "$0")/.."
QT_DIR="${QT_DIR:-$HOME/Qt/6.11.2/macos}"
VERSION=$(sed -n 's/^project(SagraOrdini VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)

# cmake: quello di sistema, quello di Qt o quello di CLion
CMAKE=$(command -v cmake || true)
for c in "$HOME/Qt/Tools/CMake/CMake.app/Contents/bin/cmake" \
         "/Applications/CLion.app/Contents/bin/cmake/mac/aarch64/bin/cmake" \
         "/Applications/CLion.app/Contents/bin/cmake/mac/x64/bin/cmake"; do
    if [ -z "$CMAKE" ] && [ -x "$c" ]; then CMAKE="$c"; fi
done
if [ -z "$CMAKE" ]; then echo "cmake non trovato: installalo o imposta il percorso nello script"; exit 1; fi
if [ ! -x "$QT_DIR/bin/macdeployqt" ]; then echo "Qt non trovato in $QT_DIR (imposta QT_DIR=...)"; exit 1; fi

echo "== Compilazione Release (versione $VERSION)"
"$CMAKE" -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$QT_DIR"
"$CMAKE" --build build-release --target SagraOrdini -j

APP="build-release/SagraOrdini.app"
echo "== Copia delle librerie Qt dentro l'app"
"$QT_DIR/bin/macdeployqt" "$APP"

echo "== Firma locale (necessaria sui Mac con chip Apple)"
codesign --force --deep --sign - "$APP"

echo "== Creazione del .dmg"
STAGE=$(mktemp -d)
cp -R "$APP" "$STAGE/Sagra Ordini.app"
ln -s /Applications "$STAGE/Applicazioni"
mkdir -p dist
DMG="dist/SagraOrdini-$VERSION.dmg"
rm -f "$DMG"
hdiutil create -volname "Sagra Ordini" -srcfolder "$STAGE" -ov -format UDZO "$DMG" >/dev/null
rm -rf "$STAGE"
echo "Fatto: $DMG"
open dist
