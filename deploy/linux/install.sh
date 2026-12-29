#!/bin/sh
# Optional: installs for the current user and adds a menu entry.   ./install.sh [--remove]
set -eu
src=$(dirname "$(readlink -f "$0")")
to=${XDG_DATA_HOME:-${HOME:?}/.local/share}; bin=${HOME:?}/.local/bin
rm -rf "${to:?}/fpvsim"
rm -f "${bin:?}/fpvsim" "${to:?}/applications/fpvsim.desktop" "${to:?}/icons/hicolor/scalable/apps/fpvsim.svg"
[ "${1:-}" = --remove ] && { echo "Removed. Settings are kept."; exit 0; }
app=$to/fpvsim
mkdir -p "$app" "$bin" "$to/applications" "$to/icons/hicolor/scalable/apps"
cp -r "$src"/. "$app/"; ln -s "$app/fpvsim" "$bin/fpvsim"
cp "$src/fpvsim.svg" "$to/icons/hicolor/scalable/apps/"
sed "s|^Exec=.*|Exec=\"$app/fpvsim\"|" "$src/fpvsim.desktop" >"$to/applications/fpvsim.desktop"
echo "Installed. Start it from the application menu or with: $bin/fpvsim"
