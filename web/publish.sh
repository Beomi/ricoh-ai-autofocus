#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Publish only the validated contents of dist, without switching the worktree.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
python3 web/build.py
node --test tests/web.test.mjs
index_dir=$(mktemp -d)
trap 'rm -f "$index_dir/index" "$index_dir/index.lock"; rmdir "$index_dir"' EXIT
export GIT_INDEX_FILE="$index_dir/index"
git read-tree --empty
git --work-tree="$PWD/dist" add --force --all -- .
tree=$(git write-tree)
git ls-tree --name-only "$tree"
set --
if [ -n "$(git ls-remote origin refs/heads/gh-pages)" ]; then
  git fetch origin refs/heads/gh-pages:refs/remotes/origin/gh-pages
  if [ "$tree" = "$(git rev-parse 'origin/gh-pages^{tree}')" ]; then
    echo "Already published."
    exit 0
  fi
  set -- -p origin/gh-pages
fi
commit=$(git commit-tree "$tree" "$@" -m "Publish Chrome installer from $(git rev-parse --short HEAD)")
git push origin "$commit:refs/heads/gh-pages"
