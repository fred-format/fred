#!/bin/sh
# Download the simd-json benchmark corpus into data/, pinned to the
# upstream commit this crate was imported from. The files are not
# committed (16 MB).
set -eu

commit=00a71f6a931f7f365c23d7fc8d1f84ad693304d3
base="https://raw.githubusercontent.com/simd-lite/simd-json/$commit/data"
cd "$(dirname "$0")/data"

for f in apache_builds canada citm_catalog event_stacktrace_10kb \
         github_events gsoc-2018 hdfs_log instruments log marine_ik mesh \
         mesh.pretty numbers random twitterescaped twitter update-center; do
    [ -f "$f.json" ] || curl -fsSL -o "$f.json" "$base/$f.json"
done
