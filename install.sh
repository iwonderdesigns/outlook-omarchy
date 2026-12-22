#!/usr/bin/env bash
set -euo pipefail

case "${1:-}" in
  -h|--help) echo 'Install Outlook and its tray widget for the current Omarchy user. Use --no-activate to skip shell activation.'; exit 0 ;;
  ""|--no-activate) ;;
  *) echo 'Expected --no-activate or no arguments.' >&2; exit 2 ;;
esac
(( $# <= 1 )) || exit 2
if (( EUID == 0 )) || ! command -v omarchy >/dev/null; then
  echo 'Run this installer as your regular Omarchy user, without sudo.' >&2
  exit 1
fi

root="$(cd "$(dirname "$0")" && pwd)"
id=iwonderdesigns.outlook
payload="$root/payload"
packages=(qt6-webengine qt6-svg)
if [[ ! -d "$payload" ]]; then
  packages+=(cmake gcc make)
fi
missing=()
for package in "${packages[@]}"; do
  pacman -Q "$package" &>/dev/null || missing+=("$package")
done
if (( ${#missing[@]} )); then
  echo "Installing missing dependencies through Omarchy: ${missing[*]}"
  omarchy pkg add "${missing[@]}"
fi

if [[ ! -d "$payload" ]]; then
  payload="$(mktemp -d)"
  trap 'rm -rf -- "$payload"' EXIT
  "$root/bin/build"
  cmake --install "$root/build" --prefix "$payload"
fi
plugin="share/outlook-omarchy/plugins/$id"
"$payload/bin/outlook-omarchy" --help >/dev/null
omarchy plugin validate "$payload/$plugin"

prefix="$HOME/.local"
dest="$HOME/.config/omarchy/plugins/$id"
install -Dm755 "$payload/bin/outlook-omarchy" "$prefix/bin/outlook-omarchy"
for file in share/applications/outlook-omarchy.desktop share/icons/hicolor/scalable/apps/outlook-omarchy.svg; do
  install -Dm644 "$payload/$file" "$prefix/$file"
done
# Keep the CMake plugin resources and the shell's active copy in sync.
for target in "$prefix/$plugin" "$dest"; do
  install -d "$target"
  cp -R -- "$payload/$plugin/." "$target/"
done
omarchy plugin validate "$dest"
if command -v update-desktop-database >/dev/null; then
  update-desktop-database -q "$prefix/share/applications" || echo 'Could not refresh the desktop entry cache.' >&2
fi
echo "Installed $prefix/bin/outlook-omarchy and $dest"
if [[ ${1:-} == --no-activate ]]; then
  exit 0
fi
if omarchy-shell shell reloadPlugins && result="$(omarchy bar put "$id" --section tray)" && [[ -n "$result" ]]; then
  echo "$result"
  echo 'Launch Outlook Omarchy from the app launcher or right-click the envelope.'
else
  echo 'Tray activation failed. Rerun this installer in your Omarchy desktop session.' >&2
  exit 1
fi
