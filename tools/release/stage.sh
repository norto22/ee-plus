#!/bin/bash
# stage.sh <EE Plus Setup.exe> - make release: hand this version's Setup to GitHub before its pull request is merged.
# Signs it and puts it, with its .sig file, into a draft release that only the owners see. Merging the pull request
# publishes that draft (tools/ci/release.sh). Run it again after every new Setup: the draft gets the new one.
set -euo pipefail
cd "$(dirname "$0")/../.."
stop() { echo "make release: $1" >&2; exit 1; }

setup=${1:-}
[ -f "$setup" ] || stop "there is no Setup at \"$setup\": make it first (BUILDING.md), or say where it is with SETUP=<file>"
version=$(python3 src/product.py get EEP_VERSION)
asset=$(python3 src/product.py get EEP_SETUP_ASSET)
tag=v$version

# Setup has to be this version, made from the source as it is committed
[ -z "$(git status --porcelain -- src)" ] || stop "src/ has changes that are not committed"
newer=$(git ls-files -z src | xargs -0 -I{} find {} -newer "$setup")
[ -z "$newer" ] || stop "${newer%%$'\n'*} is newer than Setup: make Setup again"
python3 - "$setup" "$version" <<'PY' || stop "that Setup is not version $version"
import re
import sys
with open(sys.argv[1], 'rb') as f:
    found = re.search('ProductVersion'.encode('utf-16-le') + rb'\0*((?:[0-9.]\0)+)', f.read())
sys.exit(not found or found[1].decode('utf-16-le') != sys.argv[2])
PY
[ -z "$(git ls-remote --tags origin "refs/tags/$tag")" ] || stop "$tag is out already: raise the version in src/version.h"

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp "$setup" "$work/$asset"
python3 tools/release/sign_setup.py sign "$work/$asset" "$version"

# the note that says which source it is comes last: a broken upload is never taken for a whole one
if gh release view "$tag" >/dev/null 2>&1; then
  gh release edit "$tag" --draft --notes "Setup is being sent"
else
  gh release create "$tag" --draft --title "$tag" --notes "Setup is being sent"
fi
gh release upload "$tag" "$work/$asset" "$work/$asset.sig" --clobber
gh release edit "$tag" --draft --notes "src=$(git rev-parse HEAD:src)"
echo "$tag has its Setup: merging its pull request publishes both"

# a pull request that was waiting for it is looked at again
run=$(gh run list --workflow release.yml --branch "$(git branch --show-current)" --limit 1 --json databaseId,conclusion \
  --jq '.[] | select(.conclusion == "failure") | .databaseId')
[ -z "$run" ] || gh run rerun "$run"
