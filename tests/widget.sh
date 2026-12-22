#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
export HOME="$work/home" XDG_STATE_HOME="$work/state" PATH="$work/bin:$PATH"
mkdir -p "$work/bin" "$work/plugins"
id=iwonderdesigns.outlook
cp "$root/bin/setup-widget" "$work/"
cp -R "$root/plugin/$id" "$work/plugins/"
cd "$work"
cat > bin/omarchy <<'MOCK'
#!/usr/bin/env bash
case "$*" in
  'plugin validate '*) test -f "$3/manifest.json" ;;
  'bar put iwonderdesigns.outlook --section tray') echo put >> log; echo ok ;;
  *) exit 1 ;;
esac
MOCK
cat > bin/omarchy-shell <<'MOCK'
#!/usr/bin/env bash
[[ $* == 'shell reloadPlugins' && -z ${OFFLINE:-} ]] || exit 1
echo reload >> log
MOCK
chmod +x bin/*
dest="$HOME/.config/omarchy/plugins/$id"
if OFFLINE=1 ./setup-widget; then exit 1; fi
./setup-widget
./setup-widget
diff -r "plugins/$id" "$dest"
[[ $(cat log) == $'reload\nput' ]]

echo update >> "plugins/$id/BarWidget.qml"
./setup-widget
diff -r "plugins/$id" "$dest"
[[ $(cat log) == $'reload\nput\nreload' ]]

echo custom > "$dest/BarWidget.qml"
echo update >> "plugins/$id/BarWidget.qml"
./setup-widget
[[ $(cat "$dest/BarWidget.qml") == custom ]]
mv "$dest" removed
./setup-widget
[[ ! -e "$dest" ]]
ln -s "$work/removed" "$dest"
./setup-widget
[[ -L "$dest" && $(cat log) == $'reload\nput\nreload' ]]
