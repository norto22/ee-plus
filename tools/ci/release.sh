#!/bin/bash
# release.sh check|publish - .github/workflows/release.yml runs this for a pull request into main.
#   check    its title is a new version (v1.0.0) and equals src/version.h, it has a description, and the draft release
#            that "make release" made (tools/release/stage.sh) holds a signed Setup of this very source
#   publish  the same, and Microsoft Defender has just left this very Setup alone (tools/ci/windows_trial.ps1); then that
#            draft goes out: tag and title from the title, text from the description
# From the workflow: PR_TITLE, PR_BODY, MERGED_AS (the commit on main), CLEAN (the SHA-256 of the Setup Defender left
# alone), GH_REPO, GH_TOKEN
set -euo pipefail
cd "$(dirname "$0")/../.."
bad=0
wrong() { echo "::error::$1"; bad=1; }

number='(0|[1-9][0-9]*)'
if [[ $PR_TITLE =~ ^v$number\.$number\.$number$ ]]; then
  version=$(sed -n 's/^#define EEP_VERSION  *"\(.*\)".*/\1/p' src/version.h)
  [ "$PR_TITLE" = "v$version" ] || wrong "The title is $PR_TITLE, but src/version.h says $version."
  tag=$(git ls-remote --tags origin "refs/tags/$PR_TITLE")
  [ -z "$tag" ] || wrong "$PR_TITLE has been used already."
else
  wrong 'The title must be a version and nothing else, for example v1.0.0.'
fi
[[ $PR_BODY =~ [^[:space:]] ]] || wrong "The description is empty. It becomes the release's description."
[ $bad = 0 ] || exit 1

# no release without its Setup: the launcher would find a new version and nothing to install
setup=$(python3 src/product.py get EEP_SETUP_ASSET)
made_from=$(gh release view "$PR_TITLE" --json body --jq .body 2>/dev/null || true)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
if [ -z "$made_from" ]; then
  wrong "$PR_TITLE has no Setup yet. Run: make release"
elif [ "$made_from" != "src=$(git rev-parse HEAD:src)" ]; then
  wrong "The Setup of $PR_TITLE was made from other source than this. Make it again, then run: make release"
elif ! gh release download "$PR_TITLE" --dir "$work" --pattern "$setup" --pattern "$setup.sig" ||
     ! python3 tools/release/sign_setup.py verify "$work/$setup" "$version"; then
  wrong "The Setup of $PR_TITLE is not whole or not signed for it. Run: make release"
fi
[ $bad = 0 ] || exit 1

if [ "$1" = publish ]; then
  # no look, or a look at another Setup, is not enough: players lost their launcher to Defender with 3.13.1
  sum=$(sha256sum "$work/$setup")
  if [ "${CLEAN:-}" != "${sum%% *}" ]; then
    wrong "Microsoft Defender has not looked at this Setup of $PR_TITLE (it looked at: ${CLEAN:-none}). Run the workflow again."
    exit 1
  fi
  printf '%s\n' "$PR_BODY" | gh release edit "$PR_TITLE" --draft=false --latest --target "$MERGED_AS" --title "$PR_TITLE" --notes-file -
  # "make release" can send another Setup in between: then it goes back to being a draft
  mkdir "$work/out"
  if ! gh release download "$PR_TITLE" --dir "$work/out" --pattern "$setup" --pattern "$setup.sig" ||
     ! cmp "$work/$setup" "$work/out/$setup" || ! cmp "$work/$setup.sig" "$work/out/$setup.sig"; then
    gh release edit "$PR_TITLE" --draft
    wrong "The Setup of $PR_TITLE was replaced while it was published. It is a draft again: run the workflow again."
    exit 1
  fi
fi
