#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
"$root/bin/package-omarchy"
work="$(mktemp -d)"
trap 'rm -rf -- "$work"' EXIT
export HOME="$work/test home"
export REAL_OMARCHY="$(command -v omarchy)"
export PATH="$work/bin:$PATH"
mkdir -p "$work/bin" "$HOME/.config"
cd "$work"
cp "$root/build/outlook-omarchy-$(uname -m).run" ./outlook.run

# Use Omarchy's validator, but keep package management and shell IPC isolated.
cat > bin/omarchy <<'MOCK'
#!/usr/bin/env bash
case "$*" in
  'plugin validate '*) exec "$REAL_OMARCHY" "$@" ;;
  'bar put iwonderdesigns.outlook --section tray')
    echo put >> "$HOME/log"
    if [[ -z ${NO_SHELL:-} ]]; then echo 'iwonderdesigns.outlook is on the bar'; fi ;;
  'pkg add qt6-svg') echo dependency >> "$HOME/log" ;;
  *) exit 1 ;;
esac
MOCK
cat > bin/omarchy-shell <<'MOCK'
#!/usr/bin/env bash
[[ $* == 'shell reloadPlugins' ]] || exit 1
echo reload >> "$HOME/log"
MOCK
cat > bin/pacman <<'MOCK'
#!/usr/bin/env bash
[[ $* != '-Q qt6-svg' || -z ${MISSING_SVG:-} ]]
MOCK
chmod +x bin/*
id=iwonderdesigns.outlook
plugin="$HOME/.config/omarchy/plugins/$id"
echo 'x-scheme-handler/mailto=previous.desktop' > "$HOME/.config/mimeapps.list"
MISSING_SVG=1 ./outlook.run
[[ $(cat "$HOME/log") == $'dependency\nreload\nput' ]]
"$HOME/.local/bin/outlook-omarchy" --help >/dev/null
diff -r "$root/plugin/$id" "$plugin"
cmp "$root/share/outlook-omarchy.desktop" "$HOME/.local/share/applications/outlook-omarchy.desktop"
cmp "$root/share/outlook-omarchy.svg" "$HOME/.local/share/icons/hicolor/scalable/apps/outlook-omarchy.svg"

profile="$HOME/.local/share/outlook-omarchy/QtWebEngine"
mkdir -p "$profile"
echo keep > "$profile/marker"
echo old > "$plugin/BarWidget.qml"
./outlook.run --no-activate
diff -r "$root/plugin/$id" "$plugin"
[[ $(cat "$HOME/log") == $'dependency\nreload\nput' ]]
if NO_SHELL=1 ./outlook.run 2>error; then exit 1; fi
grep -q 'Tray activation failed' error
"$root/bin/setup-omarchy" --no-activate
[[ $(cat "$profile/marker") == keep ]]
[[ $(cat "$HOME/.config/mimeapps.list") == 'x-scheme-handler/mailto=previous.desktop' ]]
echo 'Installer checks passed'
