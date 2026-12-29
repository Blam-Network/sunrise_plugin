#!/usr/bin/env bash
# Computes the Sunrise build string: {seq}.{yy}.{mm}.{dd}.{hhmm}.{branch}
# Example: 00042.26.12.17.0534.main
#
# seq comes from SUNRISE_SEQ / GITHUB_RUN_NUMBER (the CI run number) when set,
# otherwise it is the highest build tag + 1 (local convenience). The time is UTC.
#
# Prints KEY=VALUE lines, ready to append to $GITHUB_OUTPUT:
#   build_string  the build string, or "untracked version"
#   xex_version   XEX version: 0.0.{seq}.0, or 0.0.0.1 when untracked
#   seq, branch, stamp, commit
#   epoch         the build time in Unix seconds (the time the stamp shows)
#
# Env:
#   SUNRISE_BRANCH: branch name override (default: git rev-parse --abbrev-ref HEAD)
#   SUNRISE_SEQ / GITHUB_RUN_NUMBER: build sequence
#   SUNRISE_UNTRACKED=1: force the "untracked version" build
set -euo pipefail

# the local seq scan only looks at tags in this shape
BUILD_TAG_RE='^([0-9]{5})\.[0-9]{2}\.[0-9]{2}\.[0-9]{2}\.[0-9]{4}\..+$'

sha=${GITHUB_SHA:-$(git rev-parse HEAD 2>/dev/null || true)}
commit=${sha:0:7}
branch_raw=${SUNRISE_BRANCH:-$(git rev-parse --abbrev-ref HEAD 2>/dev/null || echo unknown)}

if [[ "${SUNRISE_UNTRACKED:-}" == "1" || "$branch_raw" == "HEAD" ]]; then
  echo "build_string=untracked version"
  echo "xex_version=0.0.0.1"
  echo "seq=0"
  echo "branch=$branch_raw"
  echo "stamp=00.00.00.0000"
  echo "commit=$commit"
  echo "epoch=$(date -u +%s)"
  exit 0
fi

# The build string is a git tag, a file name and a C string literal: keep it to [A-Za-z0-9._-].
branch=$(printf '%s' "$branch_raw" | sed -E -e 's#/#-#g' -e 's/[[:space:]]+/_/g' -e 's/[^A-Za-z0-9._-]/_/g')

seq=${SUNRISE_SEQ:-${GITHUB_RUN_NUMBER:-}}
if [[ ! "$seq" =~ ^[0-9]+$ ]] || (( 10#$seq == 0 )); then
  max=0
  while IFS= read -r tag; do
    if [[ "$tag" =~ $BUILD_TAG_RE ]]; then
      n=$((10#${BASH_REMATCH[1]}))
      (( n > max )) && max=$n
    fi
  done < <(git tag --list 2>/dev/null)
  seq=$((max + 1))
fi
seq=$((10#$seq))

# The XEX version's build field is 16 bits.
if (( seq > 65535 )); then
  echo "seq $seq does not fit the XEX version's 16-bit build field" >&2
  exit 1
fi

epoch=$(date -u +%s)
stamp=$(date -u -d "@$epoch" '+%y.%m.%d.%H%M')
echo "build_string=$(printf '%05d' "$seq").$stamp.$branch"
echo "xex_version=0.0.$seq.0"
echo "seq=$seq"
echo "branch=$branch"
echo "stamp=$stamp"
echo "commit=$commit"
echo "epoch=$epoch"
