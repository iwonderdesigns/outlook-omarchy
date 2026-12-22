#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf -- "$work"' EXIT
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
git init --quiet --bare "$work/remote"
git init --quiet -b main "$work/project"
cd "$work/project"
git config user.name 'Release test'
git config user.email 'test@example.invalid'
git remote add origin "$work/remote"
mkdir bin
cp "$root/bin/release" bin/
echo 'project(outlook-omarchy VERSION 1.2.3 LANGUAGES CXX)' > CMakeLists.txt

reject() {
  if bin/release "$@" >/dev/null 2>&1; then
    echo "Unexpected success for bin/release $*" >&2
    exit 1
  fi
}
bin/release --check-tag v1.2.3
reject --check-tag v1.2.30
reject --check-tag v1.2.3-beta
git add .
git commit -qm 'Initial version'
reject
git push -q origin main
touch untracked
reject
rm untracked
bin/release --dry-run
[[ -z $(git tag) && -z $(git ls-remote --tags origin) ]]
bin/release
[[ $(git cat-file -t v1.2.3) == tag ]]
[[ $(git --git-dir="$work/remote" rev-parse 'v1.2.3^{}') == "$(git rev-parse HEAD)" ]]
reject
git tag -d v1.2.3 >/dev/null
reject
echo 'Release checks passed'
