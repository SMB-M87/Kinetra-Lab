#!/usr/bin/env bash
# Prints the text of a version's release on GitHub: the version's page in docs/releases without
# its title, with its links to files on main pointed at the version's tag, so that they keep
# showing the state the text describes. release.yml and tour.yml give it to the release they
# create. See tools/release/README.md#versions.
#
# Usage: tools/release/release_text.sh [--pull-requests] VERSION
#   VERSION          the version, such as v0.1.0; its page is docs/releases/VERSION.md
#   --pull-requests  also print GitHub's list of the pull requests since the version before,
#                    folded below the text; needs gh with a token, and the tag on GitHub
# Reads GH_REPO as the repository's owner/name (default SMB-M87/Kinetra-Lab). Exits 1 when the
# version has no page, with the reason on stderr.
set -euo pipefail

repository=$(cd "$(dirname "$0")/../.." && pwd)
pull_requests=false
if [[ ${1:-} == --pull-requests ]]; then
    pull_requests=true
    shift
fi
if (($# != 1)); then
    echo "Usage: tools/release/release_text.sh [--pull-requests] VERSION" >&2
    exit 1
fi
version=$1
page=$repository/docs/releases/$version.md
slug=${GH_REPO:-SMB-M87/Kinetra-Lab}

if [[ ! -f $page ]]; then
    echo "release_text: docs/releases/$version.md not found; a version's text is normally written before its tag" >&2
    exit 1
fi

# The release has the version as its title already, so the page's own title and the blank
# lines after it go. A link to main would show a later state than the one released.
awk -v main="github.com/$slug/(blob|tree)/main/" -v tag="$version" '
    NR == 1 && /^# / { next }
    !started && /^[[:space:]]*$/ { next }
    {
        started = 1
        while (match($0, main)) {
            kind = substr($0, RSTART, RLENGTH)
            sub(/main\/$/, tag "/", kind)
            $0 = substr($0, 1, RSTART - 1) kind substr($0, RSTART + RLENGTH)
        }
        print
    }
' "$page"

if $pull_requests; then
    # GitHub starts the list at the release before this tag; for the first version it is every
    # pull request so far, which is why it is folded.
    list=$(gh api -X POST "repos/$slug/releases/generate-notes" -f tag_name="$version" --jq .body)
    printf '\n<details>\n<summary>Every pull request in this version</summary>\n\n%s\n\n</details>\n' "$list"
fi
