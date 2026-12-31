#!/usr/bin/env bash
set -e

GIT_URL="$1"
VERSION_MODE="$2"
GIT_BRANCH="$3"
GIT_TAG="$4"
GIT_COMMIT="$5"
REPO_DIR="$6"
OUT_DIR="$7"
CAPNP_ROOT="$8"

STAMP_FILE="$OUT_DIR/schemas_built_stamp"
STATE_FILE="$OUT_DIR/.lstream_revision"
CAPNP_EXE="$CAPNP_ROOT/bin/capnp"
CAPNPC_CXX="$CAPNP_ROOT/bin/capnpc-c++"

if [ -z "$GIT_URL" ] || [ -z "$REPO_DIR" ] || [ -z "$OUT_DIR" ] || [ -z "$CAPNP_ROOT" ]; then
    echo "ERROR: missing required arguments"
    exit 1
fi

if [ ! -x "$CAPNP_EXE" ]; then
    echo "ERROR: capnp executable not found: $CAPNP_EXE"
    exit 1
fi

if [ ! -x "$CAPNPC_CXX" ]; then
    echo "ERROR: capnpc-c++ executable not found: $CAPNPC_CXX"
    exit 1
fi

export PATH="$CAPNP_ROOT/bin:$PATH"

if [ -f "$STAMP_FILE" ] && [ -f "$OUT_DIR/cell.capnp.cc" ]; then
    echo "LStream schemas already present at $OUT_DIR"
    exit 0
fi

compile_schemas() {
    pushd "$OUT_DIR" >/dev/null
    for f in *.capnp; do
        echo "Generating $f"
        "$CAPNP_EXE" compile -I . -o c++ "$f"
    done
    for f in *.capnp.c++; do
        [ -e "$f" ] || continue
        mv "$f" "${f%.c++}.cc"
    done
    popd >/dev/null
}

# Committed .capnp sources are enough. Regenerate C++ with the Cap'n Proto just built,
# so CI does not need Codeberg and the headers match that compiler.
if [ -f "$OUT_DIR/cell.capnp" ]; then
    echo "Generating LStream schemas from committed sources in $OUT_DIR"
    rm -f "$OUT_DIR"/*.capnp.h "$OUT_DIR"/*.capnp.c++ "$OUT_DIR"/*.capnp.cc
    compile_schemas
    touch "$STAMP_FILE"
    echo "LStream schemas generated from committed sources."
    exit 0
fi

mkdir -p "$(dirname "$REPO_DIR")"

clone_lstream() {
    local attempt=1
    while [ "$attempt" -le 5 ]; do
        if git clone "$GIT_URL" "$REPO_DIR"; then
            return 0
        fi
        echo "LStream clone failed (attempt $attempt), retrying..."
        rm -rf "$REPO_DIR"
        sleep $((attempt * 3))
        attempt=$((attempt + 1))
    done
    return 1
}

if [ ! -d "$REPO_DIR/.git" ]; then
    if [ -e "$REPO_DIR" ]; then
        echo "ERROR: $REPO_DIR exists but is not a git clone."
        echo "Remove it so LStream schemas can be fetched automatically: rm -rf \"$REPO_DIR\""
        exit 1
    fi
    if ! clone_lstream; then
        echo "ERROR: could not clone $GIT_URL"
        exit 1
    fi
fi

cd "$REPO_DIR"
fetch_ok=0
attempt=1
while [ "$attempt" -le 5 ]; do
    if git fetch --tags origin; then
        fetch_ok=1
        break
    fi
    echo "LStream fetch failed (attempt $attempt), retrying..."
    sleep $((attempt * 3))
    attempt=$((attempt + 1))
done
if [ "$fetch_ok" -ne 1 ]; then
    echo "ERROR: could not fetch $GIT_URL"
    exit 1
fi

case "$VERSION_MODE" in
  branch)
    TARGET_REV="$(git rev-parse "origin/$GIT_BRANCH")"
    ;;
  tag)
    TARGET_REV="$(git rev-parse "refs/tags/$GIT_TAG")"
    ;;
  commit)
    TARGET_REV="$(git rev-parse "$GIT_COMMIT")"
    ;;
  *)
    echo "ERROR: unsupported VERSION_MODE=$VERSION_MODE"
    exit 1
    ;;
esac

CURRENT_REV=""
if [ -f "$STATE_FILE" ]; then
    CURRENT_REV="$(cat "$STATE_FILE")"
fi

if [ "$CURRENT_REV" = "$TARGET_REV" ] && [ -f "$STAMP_FILE" ]; then
    echo "LStream schemas already up to date: $TARGET_REV"
    exit 0
fi

git reset --hard "$TARGET_REV"

mkdir -p "$OUT_DIR"
rm -f "$OUT_DIR"/*.capnp "$OUT_DIR"/*.capnp.h "$OUT_DIR"/*.capnp.c++ "$OUT_DIR"/*.capnp.cc

if [ ! -d "$REPO_DIR/capnp" ]; then
    echo "ERROR: schema directory not found: $REPO_DIR/capnp"
    exit 1
fi

cp "$REPO_DIR"/capnp/*.capnp "$OUT_DIR"/

compile_schemas

echo "$TARGET_REV" > "$STATE_FILE"
touch "$STAMP_FILE"

echo "LStream schemas updated successfully."

