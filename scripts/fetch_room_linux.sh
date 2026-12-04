#!/usr/bin/env bash
# Clone CommonDB (ROOM) and build static libs for qmake builds.
set -euo pipefail

LIBMAN_ROOT="${1:?LibMan repository root required}"
CAPNP_ROOT="${LIBMAN_ROOT}/capnp-install"
ROOM_BUILD="${LIBMAN_ROOT}/.deps/room-build"
STAMP="${ROOM_BUILD}/libman_room_built.stamp"

ROOM_GIT_URL="${ROOM_GIT_URL:-https://github.com/IHP-GmbH/Room.git}"
ROOM_GIT_BRANCH="${ROOM_GIT_BRANCH:-main}"

room_git_clone_url() {
    local url="$1"
    local token="${LIBMAN_CORE_GIT_TOKEN:-${GITHUB_TOKEN:-}}"
    if [ -n "$token" ] && [[ "$url" == https://github.com/* ]]; then
        echo "https://x-access-token:${token}@${url#https://}"
    else
        echo "$url"
    fi
}

# Resolve Room source early (needed even when libs are already stamped).
if [ -n "${LIBMAN_ROOM_SOURCE_DIR:-}" ] && [ -d "${LIBMAN_ROOM_SOURCE_DIR}" ]; then
    ROOM_SRC="${LIBMAN_ROOM_SOURCE_DIR}"
    echo "Using local ROOM tree: ${ROOM_SRC}"
else
    ROOM_SRC="${LIBMAN_ROOT}/.deps/Room"
    if [ -f "${ROOM_SRC}/src/room_paths.h" ]; then
        echo "Using existing ROOM checkout: ${ROOM_SRC}"
    elif [ ! -d "$ROOM_SRC/.git" ]; then
        mkdir -p "$(dirname "$ROOM_SRC")"
        if [ -d "$ROOM_SRC" ] && [ -n "$(ls -A "$ROOM_SRC" 2>/dev/null || true)" ]; then
            echo "ERROR: ${ROOM_SRC} exists but is not a valid ROOM checkout" >&2
            exit 1
        fi
        clone_url="$(room_git_clone_url "$ROOM_GIT_URL")"
        echo "Cloning ROOM from ${ROOM_GIT_URL} (${ROOM_GIT_BRANCH})..."
        git clone --depth 1 --branch "$ROOM_GIT_BRANCH" "$clone_url" "$ROOM_SRC"
    fi
fi

deploy_room_python() {
    # Door Command Line (`import room`) needs the ctypes package + libroom_c.so
    # next to the door binary (…/build/python/room/).
    local so=""
    local dest="${LIBMAN_ROOT}/build/python/room"
    mkdir -p "$dest"
    if [ -d "${ROOM_SRC}/python/room" ]; then
        cp -a "${ROOM_SRC}/python/room/." "$dest/"
    fi
    so="$(find "$ROOM_BUILD" -type f \( -name 'libroom_c.so' -o -name 'room_c.so' \) 2>/dev/null | head -n1 || true)"
    if [ -n "$so" ]; then
        cp -a "$so" "$dest/"
        # Keep a copy under build/lib for door-run.sh / LD_LIBRARY_PATH.
        mkdir -p "${LIBMAN_ROOT}/build/lib"
        cp -a "$so" "${LIBMAN_ROOT}/build/lib/"
        echo "Deployed Room Python + $(basename "$so") → $dest"
    else
        echo "WARNING: libroom_c.so not found under $ROOM_BUILD — CML import room will fail" >&2
    fi
}

if [ -f "$STAMP" ]; then
    echo "ROOM already built ($STAMP)"
    # Older stamps predate room_c — build/deploy it if missing.
    if ! find "$ROOM_BUILD" -type f \( -name 'libroom_c.so' -o -name 'room_c.so' \) 2>/dev/null | grep -q .; then
        echo "Building missing room_c for Door Python console..."
        cmake -S "$ROOM_SRC" -B "$ROOM_BUILD" \
            -DCMAKE_BUILD_TYPE=Release \
            -DROOM_BOOTSTRAP_CAPNP=OFF \
            -DCAPNP_ROOT="$CAPNP_ROOT" \
            -DROOM_BUILD_TESTS=OFF \
            -DROOM_BUILD_OAS_TESTS=OFF \
            -DROOM_BUILD_EXAMPLES=ON \
            -DROOM_BUILD_PYTHON=ON
        cmake --build "$ROOM_BUILD" --target room_c -j"$(nproc 2>/dev/null || echo 2)" || true
    fi
    deploy_room_python
    exit 0
fi

if [ ! -f "${CAPNP_ROOT}/include/capnp/message.h" ]; then
    echo "ERROR: Cap'n Proto not found in ${CAPNP_ROOT}. Run capnp_install first." >&2
    exit 1
fi

cmake -S "$ROOM_SRC" -B "$ROOM_BUILD" \
    -DCMAKE_BUILD_TYPE=Release \
    -DROOM_BOOTSTRAP_CAPNP=OFF \
    -DCAPNP_ROOT="$CAPNP_ROOT" \
    -DROOM_BUILD_TESTS=OFF \
    -DROOM_BUILD_OAS_TESTS=OFF \
    -DROOM_BUILD_EXAMPLES=ON \
    -DROOM_BUILD_PYTHON=ON

cmake --build "$ROOM_BUILD" --target room room_utils room_oas gds_to_room xschem_to_room qucs_to_room room_to_gds room_to_xschem room_to_qucs room_c -j"$(nproc 2>/dev/null || echo 2)"
cmake --build "$ROOM_BUILD" --target oas_to_room -j"$(nproc 2>/dev/null || echo 2)" || true

deploy_room_python

touch "$STAMP"
echo "ROOM built in ${ROOM_BUILD}"
