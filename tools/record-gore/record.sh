#!/bin/sh
# Records the corpus that tests/gore replays: the answers of Gore's solver at the pinned revision.
#
#     tools/record-gore/record.sh <path to a Gore checkout>
#
# The checkout is only read. Its pinned revision is exported into a temporary directory, main.go is
# built and run as a package of that export, and the text it prints is stored compressed. The
# script needs git, tar, go and gzip, and no network.
set -eu

revision=742f5ddd085f180423e81632705de8c88a2724f4
# the directory of the export in which main.go becomes a package of Gore's module
package=internal/tools/recordgore

if [ $# -ne 1 ]; then
    echo "usage: $0 <path to a Gore checkout>" >&2
    exit 2
fi
gore=$1
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
corpus="$(CDPATH='' cd -- "$here/../../tests/gore/corpus" && pwd)/gore-solver-$(printf '%.7s' "$revision").txt.gz"

if ! git -C "$gore" cat-file -e "$revision^{commit}" 2>/dev/null; then
    echo "record.sh: $gore is not a Git checkout that has the commit $revision" >&2
    exit 1
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM
mkdir "$work/gore" "$work/config"
git -C "$gore" archive --format=tar --output="$work/gore.tar" "$revision"
tar -x -f "$work/gore.tar" -C "$work/gore"
mkdir -p "$work/gore/$package"
cp "$here/main.go" "$work/gore/$package/main.go"

# Nothing of the caller's Go set-up takes part, nothing is written outside the temporary directory
# and nothing is fetched: the build cache and the configuration directory, where Go keeps its
# settings and its usage counters, are temporary, and the toolchain is the local one.
(
    cd "$work/gore"
    env GOCACHE="$work/cache" XDG_CONFIG_HOME="$work/config" GOFLAGS='' GOWORK=off GOPROXY=off GOTOOLCHAIN=local \
        go run "./$package" -revision "$revision" -gore . >"$work/corpus.txt"
)

# gzip -n stores neither a name nor a time: recording twice gives the same bytes.
gzip -n -9 <"$work/corpus.txt" >"$work/corpus.txt.gz"
mv "$work/corpus.txt.gz" "$corpus"
echo "record.sh: wrote $corpus, $(wc -c <"$corpus") bytes" >&2
