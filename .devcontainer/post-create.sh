#!/bin/bash
# Clone the Athrill core next to this repository unless it is already there.
# The core is pinned to a commit of the toppers/athrill master: v3.1.0 is too
# old and no later tag exists yet.
# ATHRILL_REF / ATHRILL_COMMIT select another tag or branch and its commit.
set -eu

repo_dir="$(cd "$(dirname "$0")/.." && pwd)"
athrill_dir="$(dirname "$repo_dir")/athrill"
athrill_ref="${ATHRILL_REF:-master}"
athrill_commit="${ATHRILL_COMMIT:-94b7bc863d58d08f4bdafc982b347fa9bf0ad25b}"

if [ -d "$athrill_dir/.git" ]; then
    echo "Athrill core found: $athrill_dir"
    head="$(git -C "$athrill_dir" rev-parse HEAD)"
    if [ "$head" != "$athrill_commit" ]; then
        echo "Warning: $athrill_dir is at $head, not $athrill_ref ($athrill_commit)." >&2
    fi
else
    git -c advice.detachedHead=false clone --branch "$athrill_ref" https://github.com/toppers/athrill.git "$athrill_dir"
    git -C "$athrill_dir" checkout --quiet --detach "$athrill_commit"
    echo "Athrill core: $athrill_ref @ $athrill_commit"
fi
