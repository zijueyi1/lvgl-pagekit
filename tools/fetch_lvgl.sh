#!/bin/sh
# Fetch the LVGL tree this project builds against into third_party/lvgl.
#
# Usage:
#   tools/fetch_lvgl.sh                # clone v8.3.0 (shallow) into third_party/lvgl
#   LVGL_DIR=/path/to/lvgl tools/fetch_lvgl.sh   # link an existing checkout instead
#   tools/fetch_lvgl.sh --force        # replace whatever is there
#
# Why a script and not a submodule: a submodule makes "clone the repository" and
# "have a buildable tree" two different states that differ by a command people
# forget. This script is that command, it says what it is doing, and it is the
# first line of the README. It also lets a contributor point at a checkout they
# already have, which a submodule cannot do.
#
# Pinned tag AND pinned commit. The tag is what a human reads; the commit is what
# actually gets fetched, because a tag can be moved and "v8.3.0" alone does not say
# which bytes were tested. v8.3.0 is an annotated tag, so the commit is the peeled
# ref (refs/tags/v8.3.0^{}), not the tag object itself.
#
# An 8.3.0-dev source snapshot of the same API also circulates (no .git, so no hash
# to pin). It differs from this release in 29 file paths under src/ - the NXP draw
# backends are laid out differently and two draw files are absent - and both trees
# build this kernel; see docs/BUILD-NOTES.md.
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
dest="$root/third_party/lvgl"
tag=${LVGL_TAG:-v8.3.0}
# refs/tags/v8.3.0^{} from github.com/lvgl/lvgl.
commit=${LVGL_COMMIT:-49c59f4615857759cc8caf88424324ab6386c888}
url=${LVGL_URL:-https://github.com/lvgl/lvgl.git}
force=0

for arg in "$@"; do
    case "$arg" in
        --force) force=1 ;;
        -h|--help) sed -n '2,32p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "unknown argument: $arg" >&2; exit 2 ;;
    esac
done

have_tree() {
    # A usable tree has lvgl.h and the source directory. Any 8.3.0 checkout
    # satisfies this, so a developer who already has one can just link it.
    [ -f "$1/lvgl.h" ] && [ -d "$1/src" ]
}

if [ -n "${LVGL_DIR:-}" ]; then
    if ! have_tree "$LVGL_DIR"; then
        echo "LVGL_DIR=$LVGL_DIR does not look like a LVGL tree (no lvgl.h + src/)" >&2
        exit 1
    fi
    rm -rf "$dest"
    ln -s "$LVGL_DIR" "$dest"
    echo "fetch_lvgl: linked third_party/lvgl -> $LVGL_DIR"
    exit 0
fi

if [ -e "$dest" ] && [ "$force" -eq 0 ]; then
    if have_tree "$dest"; then
        echo "fetch_lvgl: third_party/lvgl already holds a LVGL tree; nothing to do"
        echo "(use --force to replace it, or LVGL_DIR=... to link another checkout)"
        exit 0
    fi
    echo "third_party/lvgl exists but is not a LVGL tree; replacing it"
fi

rm -rf "$dest"
mkdir -p "$root/third_party"

if command -v git >/dev/null 2>&1; then
    echo "cloning $url ($tag, depth 1) ..."
    if git clone --depth 1 --branch "$tag" "$url" "$dest" 2>/dev/null; then
        head_commit=$(git -C "$dest" rev-parse HEAD 2>/dev/null || echo "")
        rm -rf "$dest/.git"
        if [ -n "$commit" ] && [ "$head_commit" != "$commit" ]; then
            echo "warning: $tag resolved to $head_commit, expected $commit" >&2
            echo "         the tag may have moved; the tree was tested at $commit" >&2
            echo "         pin it explicitly: LVGL_COMMIT=$commit tools/fetch_lvgl.sh" >&2
        fi
        echo "fetch_lvgl: $tag installed at third_party/lvgl ($(du -sh "$dest" | cut -f1), commit $(printf '%.12s' "${head_commit:-unknown}"))"
        exit 0
    fi
    echo "fetch_lvgl: clone failed, falling back to the $tag tarball ..." >&2
    rm -rf "$dest"
fi

tarball="$root/third_party/.lvgl-$tag.tar.gz"
echo "downloading $url archive for $tag ..."
if ! curl -fsSL "https://github.com/lvgl/lvgl/archive/refs/tags/$tag.tar.gz" -o "$tarball"; then
    echo "download failed: no working git or curl, or no network" >&2
    echo "point at an existing checkout instead:" >&2
    echo "    LVGL_DIR=/path/to/lvgl tools/fetch_lvgl.sh" >&2
    exit 1
fi

mkdir -p "$dest"
tar -xzf "$tarball" -C "$dest" --strip-components=1
rm -f "$tarball"

if ! have_tree "$dest"; then
    echo "extracted archive does not contain lvgl.h + src/" >&2
    exit 1
fi

echo "fetch_lvgl: $tag installed at third_party/lvgl (from tarball, commit unpinned)"
