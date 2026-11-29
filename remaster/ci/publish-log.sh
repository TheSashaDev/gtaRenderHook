#!/usr/bin/env bash
# Publishes this job's ci*.log files to a dedicated orphan branch
# (refs/heads/$LOG_BRANCH) so build logs can be read through the GitHub
# contents API without opening the Actions UI. Never fails the job.
set -u
branch="${LOG_BRANCH:?LOG_BRANCH is not set}"
status="${JOB_STATUS:-unknown}"
dir="$(mktemp -d)"
cp ci*.log "$dir"/ 2>/dev/null || echo "no ci*.log produced by this job" > "$dir/ci.log"
{
  echo "status: $status"
  echo "sha: ${GITHUB_SHA:-}"
  echo "ref: ${GITHUB_REF:-}"
  echo "run: ${GITHUB_SERVER_URL:-}/${GITHUB_REPOSITORY:-}/actions/runs/${GITHUB_RUN_ID:-}"
  date -u +"time: %Y-%m-%dT%H:%M:%SZ"
} > "$dir/RUN.txt"
cd "$dir" || exit 0
git init -q
git config user.name "remaster-ci"
git config user.email "remaster-ci@users.noreply.github.com"
git add -A
git commit -qm "CI log: $status for ${GITHUB_SHA:0:12}"
git push -qf "https://x-access-token:${GH_TOKEN}@github.com/${GITHUB_REPOSITORY}.git" "HEAD:refs/heads/${branch}" || echo "log publish failed (read-only token?)"
exit 0
