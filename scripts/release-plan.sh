#!/bin/bash
# Decide the next release from the commits since the last tag.
# Prints the version, or nothing when no plugin code changed. Writes the notes to $1.
#
#   new plugin folder            -> minor
#   any other plugin code change -> patch
#   "Release: major|minor|patch" trailer in a commit -> that one (the largest wins)
set -euo pipefail
cd "$(dirname "$0")/.."
notes="${1:?usage: release-plan.sh <notes file>}"

code=(CMakeLists.txt cmake shared plugins ':(exclude)*.md')
last="$(git describe --tags --abbrev=0 --match 'v[0-9]*' 2>/dev/null || true)"

if [ -z "$last" ]; then
    range=HEAD
    version=0.1.0
else
    range="$last..HEAD"
    [ -n "$(git diff --name-only "$last" HEAD -- "${code[@]}")" ] || exit 0

    bump="$(git log --format='%(trailers:key=Release,valueonly)' "$range" | tr -d ' ' | grep -E '^(major|minor|patch)$' | sort -u || true)"
    if [ -z "$bump" ] && [ -n "$(git diff --diff-filter=A --name-only "$last" HEAD -- 'plugins/*/CMakeLists.txt')" ]; then
        bump=minor
    fi
    IFS=. read -r major minor patch <<< "${last#v}"
    case "$bump" in
        *major*) version="$((major + 1)).0.0" ;;
        *minor*) version="$major.$((minor + 1)).0" ;;
        *) version="$major.$minor.$((patch + 1))" ;;
    esac
fi

# Commits that touched plugin code, grouped by the area that starts their subject.
{
    git log --reverse --format='%s' "$range" -- "${code[@]}" | awk '
        {
            area = "Other"; text = $0
            if (match($0, /^[a-z0-9-]+: /)) {
                area = toupper(substr($0, 1, 1)) substr($0, 2, RLENGTH - 3)
                text = substr($0, RLENGTH + 1)
            }
            if (!(area in items)) order[++count] = area
            items[area] = items[area] "- " toupper(substr(text, 1, 1)) substr(text, 2) "\n"
        }
        END { for (i = 1; i <= count; i++) printf "### %s\n\n%s\n", order[i], items[order[i]] }'
    cat <<'NOTES'
### Install

Download and unzip `taqueria-bedoy-macos.zip`, then follow `INSTALL.txt`. Requires macOS 12 or later, on Apple silicon or Intel.

Made by 🌮 Bedoy
NOTES
} > "$notes"

echo "$version"
