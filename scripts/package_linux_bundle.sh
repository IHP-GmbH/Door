#!/usr/bin/env bash
# Package door + runtime libraries into a self-contained tar.gz bundle.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${1:-$ROOT/build}"
OUT_TAR="${2:-$ROOT/door-linux-bundle.tar.gz}"
BUNDLE_LABEL="${3:-linux}"

DIST="$ROOT/dist-bundle"
STAGE="$ROOT/.bundle-stage"
rm -rf "$DIST" "$STAGE"
mkdir -p "$DIST/bin" "$DIST/lib" "$STAGE"

find_binary() {
    local candidate
    for candidate in \
        "$BUILD_DIR/door" \
        "$BUILD_DIR/DOOR" \
        "$BUILD_DIR/release/door" \
        "$BUILD_DIR/release/DOOR"; do
        if [[ -f "$candidate" ]]; then
            echo "$candidate"
            return 0
        fi
    done
    return 1
}

BIN="$(find_binary)" || {
    echo "ERROR: door binary not found under $BUILD_DIR"
    ls -la "$BUILD_DIR" || true
    exit 1
}

cp "$BIN" "$STAGE/door"
chmod +x "$STAGE/door"

CAPNP_LIB="$ROOT/capnp-install/lib"
mkdir -p "$STAGE/lib"
if [[ -d "$CAPNP_LIB" ]]; then
    cp -a "$CAPNP_LIB"/lib*.so* "$STAGE/lib/" 2>/dev/null || true
fi

if [[ -n "${QT_ROOT_DIR:-}" && -d "${QT_ROOT_DIR}/bin" ]]; then
    export PATH="${QT_ROOT_DIR}/bin:${PATH}"
fi

DEPLOY_LDPATH="$STAGE/lib"
if [[ -n "${QT_ROOT_DIR:-}" && -d "${QT_ROOT_DIR}/lib" ]]; then
    DEPLOY_LDPATH="${DEPLOY_LDPATH}:${QT_ROOT_DIR}/lib"
fi
if [[ -n "${LD_LIBRARY_PATH:-}" ]]; then
    DEPLOY_LDPATH="${DEPLOY_LDPATH}:${LD_LIBRARY_PATH}"
fi
# linuxdeployqt runs ldd on Qt plugins (libqxcb.so); need host libs visible during packaging.
DEPLOY_LDPATH="${DEPLOY_LDPATH}:/usr/lib64:/lib64"
export LD_LIBRARY_PATH="$DEPLOY_LDPATH"

if command -v patchelf >/dev/null 2>&1; then
    patchelf --set-rpath '$ORIGIN/lib' "$STAGE/door" || true
fi

bundle_manual() {
    bash "$(dirname "$0")/bundle_qt_libs_manual.sh" "$STAGE/door" "$STAGE"
}

if [[ "${BUNDLE_SKIP_LINUXDEPLOYQT:-}" == "1" ]]; then
    bundle_manual
elif command -v linuxdeployqt >/dev/null 2>&1; then
    if ! linuxdeployqt "$STAGE/door" -bundle-non-qt-libs -always-overwrite; then
        echo "linuxdeployqt failed; falling back to manual Qt bundling." >&2
        bundle_manual
    fi
else
    echo "WARNING: linuxdeployqt not found; using manual Qt bundling."
    bundle_manual
fi

cp "$STAGE/door" "$DIST/bin/door"
for so in "$STAGE"/*.so*; do
    [[ -e "$so" ]] || continue
    cp -a "$so" "$DIST/lib/"
done
if [[ -d "$STAGE/lib" ]]; then
    cp -a "$STAGE/lib/"* "$DIST/lib/" 2>/dev/null || true
fi
if [[ -d "$STAGE/plugins" ]]; then
    cp -a "$STAGE/plugins" "$DIST/"
fi

if [[ -d "$ROOT/capnp-install/lib" ]]; then
    cp -a "$ROOT/capnp-install/lib/"lib*.so* "$DIST/lib/" 2>/dev/null || true
fi

# ROOM import/export converters (built next to door / under Room build).
ROOM_CONVERTERS=(
    gds_to_room xschem_to_room qucs_to_room oas_to_room json_to_room
    room_to_gds room_to_xschem room_to_qucs room_to_json
)
copy_converter_deps() {
    local bin="$1"
    command -v ldd >/dev/null 2>&1 || return 0
    local line lib
    while IFS= read -r line; do
        lib="$(awk '/=>/ { print $3 }' <<<"$line")"
        [[ -n "$lib" && -f "$lib" ]] || continue
        case "$lib" in
            /lib/*|/lib64/*|/usr/lib/*|/usr/lib64/*) continue ;;
        esac
        cp -an "$lib" "$DIST/lib/" 2>/dev/null || cp -a "$lib" "$DIST/lib/" 2>/dev/null || true
    done < <(ldd "$bin" 2>/dev/null || true)
}
copied_converters=0
for name in "${ROOM_CONVERTERS[@]}"; do
    src=""
    for candidate in \
        "$BUILD_DIR/$name" \
        "$BUILD_DIR/release/$name" \
        "$BUILD_DIR/bin/$name" \
        "$ROOT/.deps/Room-build/$name" \
        "$ROOT/.deps/commondb-build/$name"; do
        if [[ -f "$candidate" ]]; then
            src="$candidate"
            break
        fi
    done
    if [[ -z "$src" ]]; then
        # CMake FetchContent / nested Room build dirs.
        src="$(find "$BUILD_DIR" "$ROOT/.deps" -type f -name "$name" 2>/dev/null | head -n1 || true)"
    fi
    if [[ -z "$src" || ! -f "$src" ]]; then
        echo "WARNING: converter $name not found under $BUILD_DIR (Import may need LIBMAN_CONVERTER_DIR)" >&2
        continue
    fi
    cp -a "$src" "$DIST/bin/$name"
    chmod +x "$DIST/bin/$name"
    if command -v patchelf >/dev/null 2>&1; then
        patchelf --set-rpath '$ORIGIN/../lib' "$DIST/bin/$name" || true
    fi
    copy_converter_deps "$DIST/bin/$name"
    copied_converters=$((copied_converters + 1))
    echo "Bundled converter: $name"
done
echo "Converters bundled: $copied_converters / ${#ROOM_CONVERTERS[@]}"

if command -v patchelf >/dev/null 2>&1; then
    patchelf --set-rpath '$ORIGIN/../lib' "$DIST/bin/door" || true
fi

for dir in scripts keywords icons; do
    if [[ -d "$ROOT/$dir" ]]; then
        cp -a "$ROOT/$dir" "$DIST/"
    fi
done

# ROOM Python package + API HTML (POST_BUILD next to door in BUILD_DIR).
for src in \
    "$BUILD_DIR/python" \
    "$BUILD_DIR/release/python" \
    "$BUILD_DIR/bin/python"; do
    if [[ -d "$src/room" ]]; then
        cp -a "$src" "$DIST/python"
        echo "Bundled Room Python from $src"
        break
    fi
done
# Fallback: pure package from Room checkout (room_c filled in below).
if [[ ! -f "$DIST/python/room/__init__.py" ]]; then
    for src in \
        "${DOOR_ROOM_SOURCE_DIR:-}/python/room" \
        "${LIBMAN_ROOM_SOURCE_DIR:-}/python/room" \
        "$ROOT/.deps/Room/python/room" \
        "$ROOT/../Room/python/room"; do
        if [[ -f "$src/__init__.py" ]]; then
            mkdir -p "$DIST/python"
            cp -a "$src" "$DIST/python/room"
            echo "Bundled Room Python package from $src"
            break
        fi
    done
fi
# libroom_c.so is required for `import room` / Command Line (ctypes).
ROOM_C_SO=""
for cand in \
    "$DIST/python/room/libroom_c.so" \
    "$DIST/python/room/room_c.so" \
    "$BUILD_DIR/python/room/libroom_c.so" \
    "$BUILD_DIR/python/room/room_c.so" \
    "$BUILD_DIR/lib/libroom_c.so" \
    "$ROOT/.deps/room-build/python/libroom_c.so" \
    "$ROOT/.deps/room-build/libroom_c.so"; do
    if [[ -f "$cand" ]]; then
        ROOM_C_SO="$cand"
        break
    fi
done
if [[ -z "$ROOM_C_SO" ]]; then
    ROOM_C_SO="$(find "$BUILD_DIR" "$ROOT/.deps/room-build" -type f \( -name 'libroom_c.so' -o -name 'room_c.so' \) 2>/dev/null | head -n1 || true)"
fi
if [[ -n "$ROOM_C_SO" && -f "$ROOM_C_SO" ]]; then
    mkdir -p "$DIST/python/room" "$DIST/lib"
    dest_room="$DIST/python/room/$(basename "$ROOM_C_SO")"
    dest_lib="$DIST/lib/$(basename "$ROOM_C_SO")"
    # build/python already copied above may already contain libroom_c.so — skip same-file cp.
    if [[ "$(readlink -f "$ROOM_C_SO")" != "$(readlink -f "$dest_room" 2>/dev/null || true)" ]]; then
        cp -a "$ROOM_C_SO" "$dest_room"
    fi
    if [[ "$(readlink -f "$ROOM_C_SO")" != "$(readlink -f "$dest_lib" 2>/dev/null || true)" ]]; then
        cp -a "$ROOM_C_SO" "$dest_lib"
    elif [[ ! -f "$dest_lib" ]]; then
        cp -a "$ROOM_C_SO" "$dest_lib"
    fi
    # Ensure lib/ has a copy even when source was already under python/room.
    if [[ -f "$dest_room" && ! -f "$dest_lib" ]]; then
        cp -a "$dest_room" "$dest_lib"
    fi
    if command -v patchelf >/dev/null 2>&1; then
        patchelf --set-rpath '$ORIGIN:$ORIGIN/../../lib' "$dest_room" 2>/dev/null || true
        patchelf --set-rpath '$ORIGIN' "$dest_lib" 2>/dev/null || true
    fi
    copy_converter_deps "$dest_lib"
    echo "Bundled room_c: $(basename "$ROOM_C_SO")"
else
    echo "ERROR: libroom_c.so missing — Door Command Line cannot import room on Linux." >&2
    echo "       Build room_c (scripts/fetch_room_linux.sh) before packaging." >&2
    exit 1
fi
for src in \
    "$BUILD_DIR/docs/room-html" \
    "$BUILD_DIR/release/docs/room-html" \
    "$BUILD_DIR/bin/docs/room-html"; do
    if [[ -f "$src/python.html" ]]; then
        mkdir -p "$DIST/docs"
        cp -a "$src" "$DIST/docs/room-html"
        echo "Bundled ROOM API HTML docs from $src"
        break
    fi
done
# Fallback: copy from Room checkout if build tree was cleaned.
if [[ ! -f "$DIST/docs/room-html/python.html" ]]; then
    for src in \
        "${DOOR_ROOM_SOURCE_DIR:-}/docs/html" \
        "$ROOT/.deps/Room/docs/html" \
        "$ROOT/../Room/docs/html"; do
        if [[ -f "$src/python.html" ]]; then
            mkdir -p "$DIST/docs"
            cp -a "$src" "$DIST/docs/room-html"
            echo "Bundled ROOM API HTML docs from $src"
            break
        fi
    done
fi
for py in \
    "$BUILD_DIR/python/door_console.py" \
    "$BUILD_DIR/door_console.py" \
    "$ROOT/python/door_console.py"; do
    if [[ -f "$py" ]]; then
        mkdir -p "$DIST/python"
        cp -a "$py" "$DIST/python/door_console.py"
        break
    fi
done

# Assistant Agent Skills (next to door ELF in bin/ — applicationDirPath; also bundle root).
skills_src=""
for cand in \
    "$BUILD_DIR/agent-skills" \
    "$BUILD_DIR/bin/agent-skills" \
    "$BUILD_DIR/release/agent-skills" \
    "$ROOT/resources/agent-skills"; do
    if [[ -d "$cand" ]] && ls "$cand"/*.door-skill.* >/dev/null 2>&1; then
        skills_src="$cand"
        break
    fi
done
if [[ -n "$skills_src" ]]; then
    mkdir -p "$DIST/bin/agent-skills" "$DIST/agent-skills"
    cp -a "$skills_src"/. "$DIST/bin/agent-skills/"
    cp -a "$skills_src"/. "$DIST/agent-skills/"
    echo "Bundled agent-skills from $skills_src"
else
    echo "WARNING: agent-skills not found (resources/agent-skills or build tree)" >&2
fi

cat >"$DIST/door-run.sh" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
# Resolve symlinks so DIR is the real dist-bundle/ even when invoked via <prefix>/bin/door.
_src="${BASH_SOURCE[0]}"
while [[ -L "$_src" ]]; do
  _dir="$(cd -P "$(dirname "$_src")" && pwd)"
  _src="$(readlink "$_src")"
  [[ "$_src" != /* ]] && _src="$_dir/$_src"
done
DIR="$(cd -P "$(dirname "$_src")" && pwd)"
export LD_LIBRARY_PATH="$DIR/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$DIR/plugins${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"
# Converters live next to door in bin/; also honor explicit override.
if [[ -z "${LIBMAN_CONVERTER_DIR:-}" && -x "$DIR/bin/gds_to_room" ]]; then
  export LIBMAN_CONVERTER_DIR="$DIR/bin"
fi
# Prefer bundled Room python next to the binary (…/dist-bundle/python/room).
if [[ -f "$DIR/python/room/__init__.py" ]]; then
  export DOOR_ROOM_PYTHON="${DOOR_ROOM_PYTHON:-$DIR/python}"
  export PYTHONPATH="$DIR/python${PYTHONPATH:+:$PYTHONPATH}"
fi
if [[ -z "${ROOM_C_DLL:-}" ]]; then
  for _c in "$DIR/python/room/libroom_c.so" "$DIR/python/libroom_c.so" "$DIR/lib/libroom_c.so" "$DIR/bin/libroom_c.so"; do
    if [[ -f "$_c" ]]; then
      export ROOM_C_DLL="$_c"
      break
    fi
  done
fi
exec "$DIR/bin/door" "$@"
EOF
chmod +x "$DIST/door-run.sh"

cat >"$DIST/BUNDLE.txt" <<EOF
DOOR portable bundle ($BUNDLE_LABEL)
Built: $(date -u +%Y-%m-%dT%H:%M:%SZ)
Run: ./door-run.sh [arguments]
Requires: glibc 2.28+ (RHEL 8.10 / Rocky Linux 8 / AlmaLinux 8 compatible)
EOF

rm -rf "$STAGE"
tar -C "$ROOT" -czf "$OUT_TAR" "$(basename "$DIST")"
echo "Created $OUT_TAR"
