#!/bin/bash
# release.sh check|publish - .github/workflows/release.yml runs this for a pull request into main.
#   check    its title is a new version (v1.0.0) and equals src/version.h, and it has a description
#   publish  the same, then the release: tag and title from the title, text from the description
# From the workflow: PR_TITLE, PR_BODY, MERGED_AS (the commit on main), GH_REPO, GH_TOKEN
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

if [ "$1" = publish ]; then
  printf '%s\n' "$PR_BODY" | gh release create "$PR_TITLE" --target "$MERGED_AS" --title "$PR_TITLE" --notes-file -
fi
