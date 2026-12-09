#!/bin/sh
#
#    FVD++ installer for Linux
#
#    Installs the build dependencies with the distribution's package manager,
#    builds FVD++ from source and installs it with a menu entry, an icon and
#    the .fvd file type.
#
#    Usage: sh packaging/linux/install.sh [options]     (from a source checkout)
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
QT_DOWNLOAD_VERSION="${QT_DOWNLOAD_VERSION:-6.8.3}"

PREFIX=""
INSTALL_DEPS=1
DOWNLOAD_QT=0
ASSUME_YES=0
UNINSTALL=0
JOBS=""

usage() {
    cat <<EOF
FVD++ installer for Linux

Options:
  --prefix DIR      install below DIR (default: /usr/local as root, ~/.local otherwise)
  --user            install for the current user only (~/.local)
  --no-deps         do not install packages, only build and install
  --download-qt     build against Qt $QT_DOWNLOAD_VERSION from qt.io instead of the
                    distribution's Qt (used automatically if that is older than 6.7)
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

ask() {
    # ask "question" -> 0 for yes
    [ "$ASSUME_YES" -eq 1 ] && return 0
    [ -t 0 ] || return 1
    printf '%s [Y/n] ' "$1"
    read -r answer || return 1
    case "$answer" in [nN]*) return 1 ;; *) return 0 ;; esac
}

while [ $# -gt 0 ]; do
    case "$1" in
        --prefix) [ $# -ge 2 ] || die "--prefix needs a directory"; PREFIX="$2"; shift ;;
        --prefix=*) PREFIX="${1#--prefix=}" ;;
        --user) PREFIX="$HOME/.local" ;;
        --no-deps) INSTALL_DEPS=0 ;;
        --download-qt) DOWNLOAD_QT=1 ;;
        -j|--jobs) [ $# -ge 2 ] || die "$1 needs a number"; JOBS="$2"; shift ;;
        --jobs=*) JOBS="${1#--jobs=}" ;;
        -y|--yes) ASSUME_YES=1 ;;
        --uninstall) UNINSTALL=1 ;;
        -h|--help) usage; exit 0 ;;
        *) usage >&2; die "unknown option: $1" ;;
    esac
    shift
done

[ "$(uname -s)" = "Linux" ] || die "this installer is for Linux (use packaging/freebsd/install.sh on FreeBSD)"

if [ -z "$PREFIX" ]; then
    if [ "$(id -u)" -eq 0 ]; then PREFIX=/usr/local; else PREFIX="$HOME/.local"; fi
fi
case "$PREFIX" in /*) ;; *) PREFIX="$(pwd)/$PREFIX" ;; esac
PREFIX="${PREFIX%/}"

# Root rights: for the package manager always, for installing only when the
# prefix is not writable.
SUDO=""
if [ "$(id -u)" -ne 0 ]; then
    if command -v sudo >/dev/null 2>&1; then SUDO="sudo"
    elif command -v doas >/dev/null 2>&1; then SUDO="doas"
    fi
fi
as_root() {
    if [ "$(id -u)" -eq 0 ]; then "$@"
    elif [ -n "$SUDO" ]; then $SUDO "$@"
    else die "need root rights for: $* (install sudo or doas, or run as root)"
    fi
}
INSTALL_AS=""   # empty or as_root, decided below
prefix_writable() {
    d="$PREFIX"
    while [ ! -d "$d" ]; do d="$(dirname "$d")"; done
    [ -w "$d" ]
}
in_prefix() {
    if [ -n "$INSTALL_AS" ]; then as_root "$@"; else "$@"; fi
}

LIBDIR="$PREFIX/lib/fvd"
BINDIR="$PREFIX/bin"
SHAREDIR="$PREFIX/share"
MANIFEST="$LIBDIR/install-manifest.txt"

refresh_desktop_caches() {
    command -v update-mime-database >/dev/null 2>&1 && in_prefix update-mime-database "$SHAREDIR/mime" >/dev/null 2>&1 || true
    command -v update-desktop-database >/dev/null 2>&1 && in_prefix update-desktop-database "$SHAREDIR/applications" >/dev/null 2>&1 || true
    command -v gtk-update-icon-cache >/dev/null 2>&1 && in_prefix gtk-update-icon-cache -f -t "$SHAREDIR/icons/hicolor" >/dev/null 2>&1 || true
}

prefix_writable || INSTALL_AS=as_root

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

# ---------------------------------------------------------------------------
#  Source
# ---------------------------------------------------------------------------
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
DISTRO=""
if [ -r /etc/os-release ]; then
    # shellcheck disable=SC1091
    . /etc/os-release
    DISTRO="${ID:-} ${ID_LIKE:-}"
fi

PM=""
case " $DISTRO " in
    *" debian "*|*" ubuntu "*|*" linuxmint "*|*" pop "*) PM=apt ;;
    *" fedora "*|*" rhel "*|*" centos "*|*" rocky "*|*" almalinux "*) PM=dnf ;;
    *" arch "*|*" manjaro "*|*" endeavouros "*|*" cachyos "*) PM=pacman ;;
    *" opensuse"*|*" suse "*|*" sles "*) PM=zypper ;;
esac
if [ -z "$PM" ]; then
    for p in apt-get dnf pacman zypper; do
        if command -v "$p" >/dev/null 2>&1; then
            case "$p" in apt-get) PM=apt ;; *) PM="$p" ;; esac
            break
        fi
    done
fi

# pkg_install REQUIRED... -- OPTIONAL...
# Optional packages may not exist on every release; they are tried one by one.
pkg_install() {
    required=""; optional=""; seen_sep=0
    for p in "$@"; do
        if [ "$p" = "--" ]; then seen_sep=1; continue; fi
        if [ "$seen_sep" -eq 1 ]; then optional="$optional $p"; else required="$required $p"; fi
    done
    case "$PM" in
        apt)
            as_root apt-get update
            # shellcheck disable=SC2086
            as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y $required
            for p in $optional; do as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y "$p" || warn "package $p not available"; done ;;
        dnf)
            # shellcheck disable=SC2086
            as_root dnf install -y $required
            for p in $optional; do as_root dnf install -y "$p" || warn "package $p not available"; done ;;
        pacman)
            # shellcheck disable=SC2086
            as_root pacman -S --needed --noconfirm $required
            for p in $optional; do as_root pacman -S --needed --noconfirm "$p" || warn "package $p not available"; done ;;
        zypper)
            # shellcheck disable=SC2086
            as_root zypper --non-interactive install $required
            for p in $optional; do as_root zypper --non-interactive install "$p" || warn "package $p not available"; done ;;
    esac
}

install_build_deps() {
    say "Installing build dependencies ($PM)"
    case "$PM" in
        apt) pkg_install build-essential git qt6-base-dev qt6-base-private-dev qt6-base-dev-tools \
                 qt6-shadertools-dev libvulkan-dev libgl-dev \
                 -- qt6-shadertools-private-dev qmake6 qt6-qpa-plugins qt6-wayland mesa-vulkan-drivers shared-mime-info desktop-file-utils ;;
        dnf) pkg_install gcc-c++ make git qt6-qtbase-devel qt6-qtbase-private-devel qt6-qtshadertools-devel \
                 vulkan-headers vulkan-loader-devel \
                 -- qt6-qtwayland mesa-vulkan-drivers shared-mime-info desktop-file-utils ;;
        pacman) pkg_install base-devel git qt6-base qt6-shadertools vulkan-headers vulkan-icd-loader \
                 -- qt6-wayland shared-mime-info desktop-file-utils ;;
        zypper) pkg_install gcc-c++ make git qt6-base-devel qt6-shadertools-devel vulkan-devel \
                 -- qt6-gui-private-devel qt6-core-private-devel qt6-shadertools-private-devel \
                    qt6-wayland Mesa-vulkan-device-select shared-mime-info desktop-file-utils ;;
        *) warn "unknown distribution: install a C++ compiler, make, git, Qt 6.7+ (base with private headers,"
           warn "shadertools) and the Vulkan headers/loader yourself, then run again with --no-deps"
           return 1 ;;
    esac
}

install_downloaded_qt_deps() {
    # Python for aqtinstall plus the X11/Wayland libraries the qt.io build loads.
    case "$PM" in
        apt) pkg_install python3 python3-venv -- libxcb-cursor0 libxkbcommon-x11-0 libxcb-icccm4 libxcb-keysyms1 \
                 libxcb-image0 libxcb-render-util0 libxcb-xinerama0 libxcb-randr0 libxcb-shape0 libegl1 libfontconfig1 libdbus-1-3 ;;
        dnf) pkg_install python3 -- xcb-util-cursor xcb-util-wm xcb-util-keysyms xcb-util-image xcb-util-renderutil \
                 libxkbcommon-x11 mesa-libEGL fontconfig ;;
        pacman) pkg_install python -- xcb-util-cursor xcb-util-wm xcb-util-keysyms xcb-util-image xcb-util-renderutil libxkbcommon-x11 ;;
        zypper) pkg_install python3 -- libxcb-cursor0 libxkbcommon-x11-0 libxcb-icccm4 libxcb-keysyms1 libxcb-image0 libxcb-render-util0 ;;
    esac
}

if [ "$INSTALL_DEPS" -eq 1 ]; then
    install_build_deps || die "could not install the build dependencies"
fi
command -v git >/dev/null 2>&1 || [ -n "$SRC" ] || die "git is needed to download the source"

if [ -z "$SRC" ]; then
    say "Downloading the FVD++ source from $FVD_REPO"
    git clone --depth 1 "$FVD_REPO" "$WORK/src"
    SRC="$WORK/src"
fi

# ---------------------------------------------------------------------------
#  Qt
# ---------------------------------------------------------------------------
qt_ok() {
    # qt_ok QMAKE -> 0 if it is Qt >= 6.7
    v="$("$1" -query QT_VERSION 2>/dev/null)" || return 1
    major="${v%%.*}"; rest="${v#*.}"; minor="${rest%%.*}"
    case "$major$minor" in *[!0-9]*|"") return 1 ;; esac
    [ "$major" -gt "$QT_MIN_MAJOR" ] || { [ "$major" -eq "$QT_MIN_MAJOR" ] && [ "$minor" -ge "$QT_MIN_MINOR" ]; }
}

find_system_qmake() {
    for q in qmake6 qmake-qt6 /usr/lib/qt6/bin/qmake /usr/lib64/qt6/bin/qmake \
             /usr/lib/x86_64-linux-gnu/qt6/bin/qmake /usr/lib/aarch64-linux-gnu/qt6/bin/qmake \
             /usr/libexec/qt6/qmake qmake; do
        if command -v "$q" >/dev/null 2>&1; then
            path="$(command -v "$q")"
            v="$("$path" -query QT_VERSION 2>/dev/null || true)"
            case "$v" in 6.*) echo "$path"; return 0 ;; esac
        fi
    done
    return 1
}

QMAKE=""
if [ "$DOWNLOAD_QT" -eq 0 ]; then
    QMAKE="$(find_system_qmake || true)"
    if [ -n "$QMAKE" ] && ! qt_ok "$QMAKE"; then
        warn "the distribution's Qt is $("$QMAKE" -query QT_VERSION); FVD++ needs Qt 6.7 or newer"
        QMAKE=""
    elif [ -z "$QMAKE" ]; then
        warn "no Qt 6 qmake found"
    fi
    if [ -z "$QMAKE" ]; then
        ask "Download Qt $QT_DOWNLOAD_VERSION from qt.io (about 250 MB) and build against it?" \
            && DOWNLOAD_QT=1 || die "Qt 6.7 or newer is required"
    fi
fi

if [ "$DOWNLOAD_QT" -eq 1 ]; then
    case "$(uname -m)" in
        x86_64|amd64) AQT_HOST=linux; AQT_ARCH=linux_gcc_64; QT_SUBDIR=gcc_64 ;;
        aarch64|arm64) AQT_HOST=linux_arm64; AQT_ARCH=linux_gcc_arm64; QT_SUBDIR=gcc_arm64 ;;
        *) die "qt.io has no Qt build for $(uname -m); install Qt 6.7+ from your distribution" ;;
    esac
    [ "$INSTALL_DEPS" -eq 1 ] && { install_downloaded_qt_deps || warn "some Qt runtime libraries could not be installed"; }
    command -v python3 >/dev/null 2>&1 || die "python3 is needed to download Qt"

    # Qt is placed in its final location before building so the executable
    # finds its libraries there (qmake bakes the path into the binary).
    QT_HOME="$LIBDIR/qt"
    if [ -x "$QT_HOME/$QT_DOWNLOAD_VERSION/$QT_SUBDIR/bin/qmake" ]; then
        say "Using the Qt already downloaded to $QT_HOME"
    else
        say "Downloading Qt $QT_DOWNLOAD_VERSION with aqtinstall"
        python3 -m venv "$WORK/venv" || die "python3 venv is not available (install python3-venv)"
        "$WORK/venv/bin/pip" install --quiet aqtinstall
        "$WORK/venv/bin/aqt" install-qt "$AQT_HOST" desktop "$QT_DOWNLOAD_VERSION" "$AQT_ARCH" \
            -m qtshadertools -O "$WORK/qt"
        in_prefix mkdir -p "$QT_HOME"
        in_prefix cp -R "$WORK/qt/$QT_DOWNLOAD_VERSION" "$QT_HOME/"
    fi
    QMAKE="$QT_HOME/$QT_DOWNLOAD_VERSION/$QT_SUBDIR/bin/qmake"
    qt_ok "$QMAKE" || die "the downloaded Qt does not work: $QMAKE"
fi

say "Using Qt $("$QMAKE" -query QT_VERSION) ($QMAKE)"

# ---------------------------------------------------------------------------
#  Build
# ---------------------------------------------------------------------------
if [ -z "$JOBS" ]; then
    JOBS="$(getconf _NPROCESSORS_ONLN 2>/dev/null || nproc 2>/dev/null || echo 2)"
fi

say "Building FVD++ (this takes a few minutes)"
mkdir -p "$WORK/build"
(
    cd "$WORK/build"
    "$QMAKE" "$SRC/fvd.pro" CONFIG+=release "PREFIX=$PREFIX"
    make -j"$JOBS"
)
[ -x "$WORK/build/FVD" ] || die "the build did not produce an executable"

# ---------------------------------------------------------------------------
#  Install
# ---------------------------------------------------------------------------
say "Installing to $PREFIX"
DESKTOP="$SHAREDIR/applications/fvd.desktop"
ICON="$SHAREDIR/icons/hicolor/48x48/apps/fvd.png"
MIMEXML="$SHAREDIR/mime/packages/fvd.xml"

in_prefix mkdir -p "$LIBDIR" "$BINDIR" "$(dirname "$DESKTOP")" "$(dirname "$ICON")" "$(dirname "$MIMEXML")"
in_prefix install -m 755 "$WORK/build/FVD" "$LIBDIR/FVD"
in_prefix ln -sf "$LIBDIR/FVD" "$BINDIR/fvd"
in_prefix install -m 644 "$SRC/packaging/unix/fvd.png" "$ICON"
in_prefix install -m 644 "$SRC/packaging/unix/fvd-mime.xml" "$MIMEXML"
sed "s|@BINDIR@|$BINDIR|g" "$SRC/packaging/unix/fvd.desktop.in" > "$WORK/fvd.desktop"
in_prefix install -m 644 "$WORK/fvd.desktop" "$DESKTOP"
in_prefix mkdir -p "$LIBDIR/track_styles"   # drop extra .fvdtrack styles here

printf '%s\n' "$BINDIR/fvd" "$DESKTOP" "$ICON" "$MIMEXML" > "$WORK/manifest"
in_prefix install -m 644 "$WORK/manifest" "$MANIFEST"
in_prefix install -m 755 "$SRC/packaging/linux/install.sh" "$LIBDIR/install.sh"

refresh_desktop_caches

# Vulkan is needed for the 3D view.
if ! ls /usr/share/vulkan/icd.d/*.json /etc/vulkan/icd.d/*.json >/dev/null 2>&1; then
    warn "no Vulkan driver found: the 3D view needs one (e.g. mesa-vulkan-drivers, or your GPU vendor's driver)"
fi

say "FVD++ is installed."
echo "    Start it from your application menu or with: $BINDIR/fvd"
case ":$PATH:" in *":$BINDIR:"*) ;; *) echo "    ($BINDIR is not in your PATH)" ;; esac
echo "    Uninstall with: sh $LIBDIR/install.sh --uninstall --prefix $PREFIX"
