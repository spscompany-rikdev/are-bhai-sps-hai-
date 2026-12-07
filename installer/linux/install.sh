#!/usr/bin/env bash
# Installs SPS Browser for the current user from the unpacked tar.gz (run from the "SPS Browser" folder or give its path).
#   installer/linux/install.sh [folder]      install, register the menu entry and web link / file types
#   installer/linux/install.sh --set-default also make it the default browser
#   installer/linux/install.sh --uninstall   remove everything this script created
set -euo pipefail
APP_DIR="${HOME}/.local/opt/sps-browser"
BIN="${HOME}/.local/bin/sps-browser"
DESK="${HOME}/.local/share/applications/sps-browser.desktop"
ICON_DIR="${HOME}/.local/share/icons/hicolor/256x256/apps"
MIMES="text/html application/xhtml+xml application/pdf image/svg+xml image/webp multipart/related x-scheme-handler/http x-scheme-handler/https x-scheme-handler/ftp"

if [[ "${1:-}" == "--uninstall" ]]; then
  cur="$(xdg-settings get default-web-browser 2>/dev/null || true)"
  rm -f "$BIN" "$DESK" "$ICON_DIR/sps-browser.png"
  rm -rf "$APP_DIR"
  command -v update-desktop-database >/dev/null && update-desktop-database "${HOME}/.local/share/applications" || true
  [[ "$cur" == "sps-browser.desktop" ]] && echo "SPS Browser was your default browser: choose another one in your desktop settings."
  echo "SPS Browser removed."
  exit 0
fi

SRC="${1:-}"
if [[ "$SRC" == "--set-default" || -z "$SRC" ]]; then   # run from inside the unpacked "SPS Browser" folder, or from installer/linux of the source tree
  HERE="$(cd "$(dirname "$0")" && pwd)"
  if [[ -x "$HERE/sps_browser" ]]; then SRC="$HERE"; else SRC="$(cd "$HERE/../.." && pwd)"; fi
fi
[[ -x "$SRC/sps_browser" ]] || { echo "Cannot find the program 'sps_browser' in $SRC. Run this script from the unpacked 'SPS Browser' folder."; exit 1; }
SET_DEFAULT=0; for a in "$@"; do [[ "$a" == "--set-default" ]] && SET_DEFAULT=1; done

mkdir -p "$APP_DIR" "$(dirname "$BIN")" "$(dirname "$DESK")" "$ICON_DIR"
cp -a "$SRC"/. "$APP_DIR"/
printf '#!/usr/bin/env bash\nexec "%s/sps_browser" "$@"\n' "$APP_DIR" > "$BIN"
chmod +x "$BIN"
[[ -f "$APP_DIR/assets/sps_browser_256.png" ]] && cp "$APP_DIR/assets/sps_browser_256.png" "$ICON_DIR/sps-browser.png" || true
[[ -f "$APP_DIR/chrome-sandbox" ]] && echo "Note: for the Chromium sandbox run once: sudo chown root \"$APP_DIR/chrome-sandbox\" && sudo chmod 4755 \"$APP_DIR/chrome-sandbox\" (SPS Browser also protects itself with bubblewrap)."
sed "s#^Exec=sps-browser %U#Exec=\"$BIN\" %U#; s#^Exec=sps-browser\$#Exec=\"$BIN\"#" "$SRC/sps-browser.desktop" > "$DESK" 2>/dev/null || sed "s#^Exec=sps-browser %U#Exec=\"$BIN\" %U#; s#^Exec=sps-browser\$#Exec=\"$BIN\"#" "$HERE/sps-browser.desktop" > "$DESK"
chmod 755 "$DESK"
command -v update-desktop-database >/dev/null && update-desktop-database "${HOME}/.local/share/applications" || true
command -v gtk-update-icon-cache >/dev/null && gtk-update-icon-cache -q -t "${HOME}/.local/share/icons/hicolor" || true
if [[ $SET_DEFAULT == 1 ]]; then
  xdg-settings set default-web-browser sps-browser.desktop
  for m in $MIMES; do xdg-mime default sps-browser.desktop "$m"; done
  echo "SPS Browser is now the default browser."
fi
echo "SPS Browser installed. Start it from the menu or with: sps-browser"
