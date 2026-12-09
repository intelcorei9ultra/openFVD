#!/bin/sh
#
#    FVD++ installer for FreeBSD
#
#    Installs the build dependencies with pkg, builds FVD++ from source and
#    installs it with a menu entry, an icon and the .fvd file type.
#
#    Usage: sh packaging/freebsd/install.sh [options]   (from a source checkout)
#           sh install.sh [options]                     (anywhere: clones the source)
#
#    This program is free software: you can redistribute it and/or modify
#    it under the terms of the GNU General Public License as published by
#    the Free Software Foundation, either version 3 of the License, or
#    (at your option) any later version.

set -eu

FVD_REPO="${FVD_REPO:-https://github.com/intelcorei9ultra/openFVD.git}"
QT_MIN_MAJOR=6
QT_MIN_MINOR=7

PREFIX=""
INSTALL_DEPS=1
ASSUME_YES=0
UNINSTALL=0
JOBS=""

usage() {
    cat <<EOF
FVD++ installer for FreeBSD

Options:
  --prefix DIR      install below DIR (default: /usr/local as root, ~/.local otherwise)
  --user            install for the current user only (~/.local)
  --no-deps         do not install packages, only build and install
  -j, --jobs N      parallel build jobs (default: number of CPUs)
  -y, --yes         do not ask questions
  --uninstall       remove an installed FVD++ (use the same --prefix/--user)
  -h, --help        show this help

Environment: FVD_REPO (git URL used when not run from a checkout).
EOF
}

say()  { printf '\033[1;34m==>\033[0m %s\n' "$*"; }
warn() { printf '\033[1;33mwarning:\033[0m %s\n' "$*" >&2; }
die()  { printf '\033[1;31merror:\033[0m %s\n' "$*" >&2; exit 1; }

while [ $# -gt 0 ]; do
    case "$1" in
        --prefix) [ $# -ge 2 ] || die "--prefix needs a directory"; PREFIX="$2"; shift ;;
        --prefix=*) PREFIX="${1#--prefix=}" ;;
        --user) PREFIX="$HOME/.local" ;;
        --no-deps) INSTALL_DEPS=0 ;;
        -j|--jobs) [ $# -ge 2 ] || die "$1 needs a number"; JOBS="$2"; shift ;;
        --jobs=*) JOBS="${1#--jobs=}" ;;
        -y|--yes) ASSUME_YES=1 ;;
        --uninstall) UNINSTALL=1 ;;
        -h|--help) usage; exit 0 ;;
        *) usage >&2; die "unknown option: $1" ;;
    esac
    shift
done

[ "$(uname -s)" = "FreeBSD" ] || die "this installer is for FreeBSD (use packaging/linux/install.sh on Linux)"

if [ -z "$PREFIX" ]; then
    if [ "$(id -u)" -eq 0 ]; then PREFIX=/usr/local; else PREFIX="$HOME/.local"; fi
fi
case "$PREFIX" in /*) ;; *) PREFIX="$(pwd)/$PREFIX" ;; esac
PREFIX="${PREFIX%/}"

SUDO=""
if [ "$(id -u)" -ne 0 ]; then
    if command -v doas >/dev/null 2>&1; then SUDO="doas"
    elif command -v sudo >/dev/null 2>&1; then SUDO="sudo"
    fi
fi
as_root() {
    if [ "$(id -u)" -eq 0 ]; then "$@"
    elif [ -n "$SUDO" ]; then $SUDO "$@"
    else die "need root rights for: $* (install doas or sudo, or run as root)"
    fi
}
INSTALL_AS=""
prefix_writable() {
    d="$PREFIX"
    while [ ! -d "$d" ]; do d="$(dirname "$d")"; done
    [ -w "$d" ]
}
in_prefix() {
    if [ -n "$INSTALL_AS" ]; then as_root "$@"; else "$@"; fi
}
prefix_writable || INSTALL_AS=as_root

LIBDIR="$PREFIX/lib/fvd"
BINDIR="$PREFIX/bin"
SHAREDIR="$PREFIX/share"
MANIFEST="$LIBDIR/install-manifest.txt"

refresh_desktop_caches() {
    command -v update-mime-database >/dev/null 2>&1 && in_prefix update-mime-database "$SHAREDIR/mime" >/dev/null 2>&1 || true
    command -v update-desktop-database >/dev/null 2>&1 && in_prefix update-desktop-database "$SHAREDIR/applications" >/dev/null 2>&1 || true
    command -v gtk-update-icon-cache >/dev/null 2>&1 && in_prefix gtk-update-icon-cache -f -t "$SHAREDIR/icons/hicolor" >/dev/null 2>&1 || true
}

# ---------------------------------------------------------------------------
#  Uninstall
# ---------------------------------------------------------------------------
if [ "$UNINSTALL" -eq 1 ]; then
    [ -f "$MANIFEST" ] || die "no FVD++ installation found in $PREFIX (missing $MANIFEST)"
    say "Removing FVD++ from $PREFIX"
    while IFS= read -r f; do
        [ -n "$f" ] && in_prefix rm -f "$f"
    done < "$MANIFEST"
    in_prefix rm -rf "$LIBDIR"
    refresh_desktop_caches
    say "FVD++ was removed. Your settings stay in ~/.config/FVD and ~/.local/share/FVD."
    exit 0
fi

WORK="$(mktemp -d "${TMPDIR:-/tmp}/fvd-install.XXXXXX")"
cleanup() { rm -rf "$WORK"; }
trap cleanup EXIT
trap 'cleanup; exit 130' INT TERM

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
if [ -f "$SCRIPT_DIR/../../fvd.pro" ]; then
    SRC="$(cd "$SCRIPT_DIR/../.." && pwd)"
else
    SRC=""
fi

# ---------------------------------------------------------------------------
#  Dependencies
# ---------------------------------------------------------------------------
if [ "$INSTALL_DEPS" -eq 1 ]; then
    say "Installing build dependencies (pkg)"
    PKG_YES=""
    [ "$ASSUME_YES" -eq 1 ] && PKG_YES="-y"
    # shellcheck disable=SC2086
    as_root pkg install $PKG_YES qt6-base qt6-shadertools vulkan-headers vulkan-loader gmake git pkgconf \
        || die "could not install the build dependencies"
    for p in qt6-wayland mesa-dri shared-mime-info desktop-file-utils; do
        # shellcheck disable=SC2086
        as_root pkg install $PKG_YES "$p" || warn "package $p not available"
    done
fi

if [ -z "$SRC" ]; then
    command -v git >/dev/null 2>&1 || die "git is needed to download the source"
    say "Downloading the FVD++ source from $FVD_REPO"
    git clone --depth 1 "$FVD_REPO" "$WORK/src"
    SRC="$WORK/src"
fi

# ---------------------------------------------------------------------------
#  Qt
# ---------------------------------------------------------------------------
QMAKE=""
for q in qmake6 /usr/local/lib/qt6/bin/qmake qmake; do
    if command -v "$q" >/dev/null 2>&1; then
        candidate="$(command -v "$q")"
        case "$("$candidate" -query QT_VERSION 2>/dev/null || true)" in
            6.*) QMAKE="$candidate"; break ;;
        esac
    fi
done
[ -n "$QMAKE" ] || die "no Qt 6 qmake found (pkg install qt6-base qt6-shadertools)"

QT_VERSION="$("$QMAKE" -query QT_VERSION)"
major="${QT_VERSION%%.*}"; rest="${QT_VERSION#*.}"; minor="${rest%%.*}"
if [ "$major" -lt "$QT_MIN_MAJOR" ] || { [ "$major" -eq "$QT_MIN_MAJOR" ] && [ "$minor" -lt "$QT_MIN_MINOR" ]; }; then
    die "Qt $QT_VERSION is too old: FVD++ needs Qt 6.7 or newer (pkg upgrade, or switch pkg to the latest branch)"
fi
say "Using Qt $QT_VERSION ($QMAKE)"

# ---------------------------------------------------------------------------
#  Build
# ---------------------------------------------------------------------------
if [ -z "$JOBS" ]; then
    JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 2)"
fi
MAKE=make
command -v gmake >/dev/null 2>&1 && MAKE=gmake

say "Building FVD++ (this takes a few minutes)"
mkdir -p "$WORK/build"
(
    cd "$WORK/build"
    "$QMAKE" "$SRC/fvd.pro" CONFIG+=release "PREFIX=$PREFIX"
    "$MAKE" -j"$JOBS"
)
[ -x "$WORK/build/FVD" ] || die "the build did not produce an executable"

# ---------------------------------------------------------------------------
#  Install
# ---------------------------------------------------------------------------
say "Installing to $PREFIX"
DESKTOP="$SHAREDIR/applications/fvd.desktop"
ICON="$SHAREDIR/icons/hicolor/48x48/apps/fvd.png"
MIMEXML="$SHAREDIR/mime/packages/fvd.xml"

in_prefix mkdir -p "$LIBDIR/track_styles" "$BINDIR" "$(dirname "$DESKTOP")" "$(dirname "$ICON")" "$(dirname "$MIMEXML")"
in_prefix install -m 755 "$WORK/build/FVD" "$LIBDIR/FVD"
in_prefix ln -sf "$LIBDIR/FVD" "$BINDIR/fvd"
in_prefix install -m 644 "$SRC/packaging/unix/fvd.png" "$ICON"
in_prefix install -m 644 "$SRC/packaging/unix/fvd-mime.xml" "$MIMEXML"
sed "s|@BINDIR@|$BINDIR|g" "$SRC/packaging/unix/fvd.desktop.in" > "$WORK/fvd.desktop"
in_prefix install -m 644 "$WORK/fvd.desktop" "$DESKTOP"

printf '%s\n' "$BINDIR/fvd" "$DESKTOP" "$ICON" "$MIMEXML" > "$WORK/manifest"
in_prefix install -m 644 "$WORK/manifest" "$MANIFEST"
in_prefix install -m 755 "$SRC/packaging/freebsd/install.sh" "$LIBDIR/install.sh"

refresh_desktop_caches

if ! ls /usr/local/share/vulkan/icd.d/*.json /usr/local/etc/vulkan/icd.d/*.json >/dev/null 2>&1; then
    warn "no Vulkan driver found: the 3D view needs one (pkg install mesa-dri, with drm-kmod loaded)"
fi

say "FVD++ is installed."
echo "    Start it from your application menu or with: $BINDIR/fvd"
case ":$PATH:" in *":$BINDIR:"*) ;; *) echo "    ($BINDIR is not in your PATH)" ;; esac
echo "    Uninstall with: sh $LIBDIR/install.sh --uninstall --prefix $PREFIX"
